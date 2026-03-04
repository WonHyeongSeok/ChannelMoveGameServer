# Portfolio Interview Prep — C++ Game Server

> This file is a study guide for explaining your project in a technical interview.
> Each section covers **what an interviewer is likely to ask**, **what they are really testing**, and **how to answer well**.

---

## 1. Overall Architecture

### Q: Walk me through the architecture of your game server system.

**What they're testing:** Big-picture thinking, ability to explain a distributed system clearly.

**Answer outline:**
- Three server processes: **LoginServer** (auth), **GameServer** (gameplay), **ChannelServer** (load balancing / channel routing).
- Shared networking engine: **AsioServerCore** (static lib) — Boost.Asio async I/O, object pool, job queue, reader-writer lock.
- Persistence: **SQLite** for player data via a dedicated `DBWorker` thread; **Redis** (stub in current code) for short-lived channel-move cache.
- Client auth flow: Client → LS (get token + GS address) → GS (connect with token).
- Channel move: GS-A → CS (request) → CS issues token, notifies GS-B → CS replies with GS-B address → client reconnects to GS-B.

**Good follow-up to mention:** Each game room inherits `JobQueue` so all game-state mutations happen on one logical thread per room, avoiding per-call mutex locking.

---

## 2. Networking — Boost.Asio

### Q: Why did you choose Boost.Asio instead of raw IOCP or epoll?

**What they're testing:** Understanding of async I/O models; ability to justify technology choices.

**Key points:**
- Boost.Asio provides a cross-platform proactor pattern (IOCP on Windows, epoll on Linux) with a unified API.
- Avoids boilerplate OVERLAPPED / IOCP handle management.
- `io_context::run()` on N threads gives a natural thread pool — handlers are already serialized per socket.
- Trade-off: slightly higher abstraction overhead vs. hand-tuned IOCP; acceptable for the project scope.

### Q: How do you prevent data races in your session handlers?

**Key points:**
- Network callbacks (async_read/write completions) run on io_context threads — each socket's handlers are logically serialized by Asio's strand model.
- Game-state mutations (room state) are queued via `DoAsync` onto the room's `JobQueue` — single writer per room.
- `GameSessionManager` and `AuthTokenManager` use a `ReadWriteLock` with `READ_LOCK`/`WRITE_LOCK` macros.

---

## 3. Memory Management

### Q: How did you handle memory allocation for a high-throughput server?

**What they're testing:** Awareness of heap fragmentation, allocator design, object pooling.

**Key points:**
- `MemoryPool` divides heap into size classes (e.g., 32, 64, 128, 256 … bytes).
- Thread-local free-list per size class → most allocations never touch a global lock.
- `ObjectPool<T>` provides typed pools for frequently created/destroyed game objects (Player, Monster).
- `SendBuffer` is ref-counted and pool-backed; broadcast to N players shares one buffer without N copies.
- `operator new/delete` overridden via `Allocator.h` so all `new` expressions automatically use the pool.

### Q: What is the SendBuffer and why is it ref-counted?

**Key points:**
- Server often needs to broadcast the same packet (e.g., S_MOVE) to every player in a room.
- Without ref-counting: N copies of the buffer for N players → O(N) allocation per broadcast.
- With ref-counting: one allocation, incremented ref for each async_write; returned to pool when last write completes.

---

## 4. Concurrency & Locking

### Q: Explain your locking strategy. How do you avoid deadlocks?

**What they're testing:** Practical concurrency knowledge; awareness of deadlock conditions.

**Key points:**
- Custom `ReadWriteLock` with reader-writer semantics: multiple concurrent readers, exclusive writer.
- `DeadLockProfiler` records lock acquisition order per thread and asserts on cycles in debug mode — surfaces deadlocks at test time rather than production.
- `CoreTLS.h` stores per-thread `LockStack` to track currently held locks.
- Design goal: game rooms use `JobQueue` (no lock needed for game state), so locks are only needed for global registries (SessionManager, AuthTokenManager).

### Q: What is a JobQueue and why is it better than a mutex per room?

**Key points:**
- A `JobQueue` is an MPSC queue of `std::function` tasks.
- Any thread can `Push` a job; a single "owner" thread drains and executes them.
- Avoids lock contention: instead of every packet handler locking the room, it just enqueues a lightweight closure.
- `DoAsync(&GameRoom::HandleMove, id, x, y, z)` — syntactic sugar that captures arguments and pushes to the room's queue.

---

## 5. Protobuf & Packet Protocol

### Q: Why protobuf? How does your packet framing work?

**Key points:**
- Protobuf provides schema-enforced serialization with backward/forward compatibility — easy to add fields without breaking older clients.
- Packet layout: `PacketHeader (4 bytes: uint16 size + uint16 id)` followed by a variable-length protobuf body.
- `PacketSession` accumulates incoming bytes in `ReceiveBuffer`; only calls `OnRecvPacket` once a full packet (`header.size` bytes) is available — handles TCP fragmentation correctly.
- Outgoing: `ProtoPacket::MakeXxx()` helpers serialize into a `SendBuffer` and return it ready to call `Send`.

### Q: How do you handle TCP stream fragmentation?

**Key points:**
- `ReceiveBuffer` is a circular buffer with separate read/write cursors.
- On each `async_read_some` completion, write cursor advances.
- `PacketSession::ProcessPackets` checks if `write - read >= sizeof(PacketHeader)`, then checks if full packet body is available.
- If not enough data: leave in buffer, wait for next read callback.

---

## 6. Channel System

### Q: Explain the channel move flow in detail.

(This is a high-value question — you implemented this yourself.)

**Step-by-step:**
1. Client sends `C_CHANNEL_LIST` → GS-A relays to ChannelServer via `ChannelServerConnector`.
2. CS replies with `S_CHANNEL_LIST` (all channels, player counts, availability).
3. Client picks a channel, sends `C_CHANNEL_MOVE(target_server_id)`.
4. GS-A serializes player state to **Redis** (JSON, TTL 60s).
5. GS-A relays move request to CS.
6. CS generates a **one-time token**, sends `CS_MOVE_NOTIFY` to GS-B, replies `S_CHANNEL_MOVE` to GS-A with GS-B IP/port/token.
7. Client receives `S_CHANNEL_MOVE`, closes socket to GS-A, connects to GS-B.
8. Client sends `C_LOGIN(name, token)` to GS-B.
9. GS-B `HandleLogin` calls `AuthTokenManager::ConsumeToken` — sees `playerName == ""` → channel-move path.
10. GS-B reads Redis key `player:{id}:cache`, deserializes JSON → player object, deletes key.
11. Player enters room on GS-B — **no DB round-trip**.

### Q: Why store the player in Redis rather than just re-loading from DB?

**Key points:**
- DB load is slow (disk I/O, potentially network call) and would cause noticeable lag during channel transition.
- Redis is in-memory → microsecond latency.
- The Redis cache is **one-time-use** (deleted immediately after load) — no stale-state risk.
- If Redis miss (e.g., Redis restart), fall back to DB load automatically.

### Q: How do you distinguish a channel-move token from a login token?

**Key points:**
- `IssueToken(playerId, playerName)` — `playerName` is non-empty (set by LoginServer).
- `StoreToken(token, playerId)` — `playerName` is `""` (empty string marker).
- `ConsumeToken` returns `AuthTokenInfo`; caller checks `info.playerName.empty()` to branch.

---

## 7. Database Design

### Q: How do you handle slow database operations without blocking the network?

**Key points:**
- `DBWorker` is a single dedicated thread with its own `LockQueue<function>`.
- Network thread calls `DBWorker::Instance().PostWithCallback(dbTask, callbackQueue, callback)`.
- `dbTask` runs on the DB thread (blocking I/O is fine here).
- On completion, `callback` is pushed onto `callbackQueue` (the room's `JobQueue`) — result is delivered back on the room thread without blocking the network.
- This is a completion-callback pattern analogous to Node.js async DB calls.

---

## 8. Design Decisions & Trade-offs (Likely Follow-ups)

| Question | Key Point |
|---|---|
| Why not use shared_ptr everywhere with no explicit locking? | Ref-count updates are atomic but the pointed-to object still needs external sync if mutated by multiple threads |
| How would you scale beyond one ChannelServer? | Make CS stateless; store channel registry in Redis; run multiple CS instances behind a load balancer |
| What would you do differently in production? | TLS for all connections; real Redis impl (hiredis); proper credential hashing; graceful shutdown with drain period; structured logging (JSON) |
| How do you test this without a real client? | DummyClient project: single/multi/load test modes; `ChannelMoveTest()` for end-to-end channel move simulation |
| Why SQLite? | Zero-ops for a portfolio project; swap path to MySQL/PostgreSQL is isolated behind `IDBManager` interface |
| What is the AOI (Area of Interest) system? | `InterestManager` + `SpatialGrid` — only broadcast S_MOVE/S_ATTACK to players within N cells of the actor; reduces network traffic quadratically as room population grows |

---

## 9. Things to Know Cold (no hesitation expected)

- What `PacketHeader` contains and why both fields are `uint16_t`.
- The difference between `DoAsync` and a direct function call on a `GameRoom`.
- What happens to in-flight async ops when a socket is closed (answer: they complete with `operation_aborted`).
- Why `token` is a reserved identifier in Boost.Asio MSVC context (completion token parameter) and how you fixed it (renamed to `authToken`).
- The difference between `READ_LOCK` and `WRITE_LOCK` and when to use each.
- What `CRASH(cause)` does (null-pointer dereference → structured exception → crash dump).
- Why `PlayerName == ""` is safe as a channel-move marker (login tokens always have a non-empty name).

---

## 10. Where to Study More

| Topic | Resource |
|---|---|
| Boost.Asio async model | Boost docs + Christopher Kohlhoff's asio examples |
| IOCP internals (comparison) | "Windows via C/C++" — Richter & Nassare, Chapter 11 |
| Lock-free data structures | Anthony Williams — "C++ Concurrency in Action" |
| Protobuf | https://protobuf.dev/programming-guides/proto3/ |
| Redis | https://redis.io/docs/data-types/strings/ (GET/SET/DEL, TTL, atomicity) |
| Game server architecture | "Game Programming Patterns" (Nystrom) — Service Locator, Object Pool, Game Loop |
| DeadLock detection | Understand Kahn's algorithm (cycle detection in directed graphs) — used conceptually in DeadLockProfiler |
