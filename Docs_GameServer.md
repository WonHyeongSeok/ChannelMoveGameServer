# GameServer — 아키텍처 및 구현 가이드

## 개요

GameServer는 핵심 게임플레이 프로세스입니다. 실시간 플레이어 세션, 게임 룸, 전투, 채팅, 아이템, 퀘스트, 길드, 파티, 존 샤딩, 랭킹을 관리합니다. 상위 서버로는 LoginServer(인증 토큰 검증)와 ChannelServer(크로스서버 채널 이동)에 연결되고, 하위 서버로는 SQLite DB(DBWorker 경유)와 Redis(IRedisClient 경유)에 연결됩니다.

---

## 디렉토리: `GameServer/`

| 파일 | 역할 |
|---|---|
| `GameServer.cpp` | 진입점 — `server.cfg` 읽기, `ServerService` 시작, 시그널 핸들러 등록 |
| `ServerService.cpp/.h` | `boost::asio::io_context` 래퍼; `Listener`와 워커 스레드 풀 관리 |
| `GameSession.cpp/.h` | 연결당 세션; `Player` 하나를 소유; 수신 패킷 라우팅; 로그인/채널이동 흐름 처리 |
| `GameSessionManager.cpp/.h` | 모든 활성 `GameSession` 포인터의 스레드 안전 레지스트리 |
| `PacketHandler.cpp/.h` | 무상태 디스패처; 수신 protobuf 패킷을 역직렬화하여 `GameSession` 또는 `GameRoom` 메서드 호출 |
| `ProtoPacket.h` | 송신 protobuf 메시지를 `SendBuffer`로 직렬화하는 `MakeXxx()` 헬퍼 모음 |
| `GameRoom.cpp/.h` | 단일 룸 게임 로직 틱; 플레이어 맵·몬스터 맵·아이템 드롭 보관; `EnterRoom`, `LeaveRoom`, `HandleMove`, `HandleAttack`, `HandleChat`, 존 이동, 파티/길드 이벤트 처리 |
| `RoomManager.cpp/.h` | `GameRoom` 인스턴스 팩토리/레지스트리 |
| `Player.cpp/.h` | 플레이어 상태: 위치, 스탯(`StatInfo`), 인벤토리, 파티/길드 소속 |
| `Monster.cpp/.h` | 몬스터 AI 틱, HP, 어그로 |
| `MonsterManager.cpp/.h` | 모든 몬스터 스폰 및 틱 스케줄링 |
| `InterestManager.cpp/.h` | AOI(관심 영역) 근접 브로드캐스트 필터링 |
| `SpatialGrid.cpp/.h` | O(1) 인접 쿼리를 위한 고정 셀 공간 그리드 |
| `ZoneManager.cpp/.h` | 존 메타데이터 레지스트리 (존 ID → 존 정보) |
| `ZoneShardManager.cpp/.h` | 부하 분산을 위해 플레이어를 존 샤드에 할당 |
| `ChannelServerConnector.cpp/.h` | GS → ChannelServer 아웃바운드 TCP 연결; `C_CHANNEL_LIST`/`C_CHANNEL_MOVE` 요청 전달; `CS_MOVE_NOTIFY` 수신 |
| `AuthTokenManager.cpp/.h` | 프로세스 내 토큰 저장소; `IssueToken`(로그인 흐름)과 `StoreToken`(채널 이동, `playerName`을 빈 문자열로 마킹) |
| `DBWorker.cpp/.h` | 블로킹 DB 호출을 네트워크 스레드에서 오프로드하는 스레드 안전 비동기 태스크 큐 |
| `DBManager.cpp/.h` | 추상 DB 인터페이스 |
| `DBManagerMySQL.cpp/.h` | `IDBManager`의 SQLite(MySQL 호환 API 헤더 사용) 구현체 |
| `IRedisClient.h` / `RedisClientStub` | Redis 인터페이스(Get/Set/Del) + 스텁; 실 운영 시 hiredis 구현체로 교체 |
| `Logger.cpp/.h` | `LOG_INFO` / `LOG_WARN` / `LOG_ERROR` 매크로 → 타임스탬프 포함 콘솔+파일 출력 |
| `ServerConfig.cpp/.h` | 싱글톤 INI 스타일 설정 리더 (`server.cfg`) |
| `Party`, `PartyManager` | 파티 생성, 초대/수락/탈퇴, 공유 XP 브로드캐스트 |
| `Guild`, `GuildManager` | 길드 CRUD, 초대/수락/탈퇴, 길드 채팅 |
| `ItemData.h`, `ItemManager` | 아이템 템플릿 레지스트리 |
| `SkillData.h`, `SkillManager` | 스킬 템플릿 레지스트리 |
| `NpcData.h`, `NpcManager` | NPC/상점 데이터 레지스트리 |
| `QuestData.h`, `QuestManager` | 퀘스트 템플릿 + 플레이어 진행 상황 |
| `RankingCache`, `RankingManager` | 주기적 DB 읽기로 갱신되는 메모리 내 리더보드 캐시 |
| `TickManager.cpp/.h` | `boost::asio::steady_timer`를 통한 룸별 업데이트 틱 구동 |

---

## 핵심 설계 패턴

### 세션 라이프사이클
```
클라이언트 TCP 연결
  → Listener::Accept
    → GameSession::OnConnected       (Player 스텁 생성)
      → PacketHandler::HandlePacket  (모든 패킷 라우팅)
        → GameSession::HandleLogin   (토큰 검증, 캐릭터 로드)
          → GameRoom::EnterRoom      (DoAsync 경유)
...
클라이언트 TCP 연결 해제
  → GameSession::OnDisconnected      (비동기 DB 저장, LeaveRoom)
```

### 스레드 모델
- **네트워크 스레드** (`io_context` 워커): 모든 비동기 I/O 콜백 처리; 절대 블로킹하지 않음.
- **DB 스레드** (`DBWorker`): 단일 전용 스레드; 블로킹 DB 호출이 허용되는 유일한 장소.
- **룸/JobQueue**: 각 `GameRoom`은 `JobQueue`를 상속; 크로스 스레드 호출은 `DoAsync()`/`PostWithCallback()` 사용.

### 채널 이동 흐름 (GS 측)
1. 클라이언트가 `C_CHANNEL_LIST` 전송 → GS가 `ChannelServerConnector`를 통해 ChannelServer로 중계.
2. ChannelServer가 `S_CHANNEL_LIST` 응답 → GS가 클라이언트로 전달.
3. 클라이언트가 `C_CHANNEL_MOVE` 전송 → GS가 플레이어를 Redis JSON으로 직렬화(`GameRoom::SavePlayerToRedis`), 이동 요청을 ChannelServer로 중계.
4. ChannelServer가 GS-B에게 `CS_MOVE_NOTIFY`로 토큰과 함께 알림 → GS-B가 `AuthTokenManager::StoreToken` 호출.
5. ChannelServer가 클라이언트에게 `S_CHANNEL_MOVE`(GS-B IP/포트/토큰) 응답.
6. 클라이언트가 GS-B에 재접속 후 `C_LOGIN`(토큰 포함) 전송.
7. GS-B `HandleLogin`에서 `playerName.empty()` 감지 → Redis 읽기 → DB 스킵 → `EnterRoom`.

### 토큰 구분 규칙
| 메서드 | `playerName` 필드 | 의미 |
|---|---|---|
| `IssueToken` | 비어있지 않은 이름 | LoginServer에서 발급한 일반 로그인 토큰 |
| `StoreToken` | `""` (빈 문자열) | 채널 이동 토큰; GS-B에서 Redis 로드 트리거 |

---

## 설정 파일 — `server.cfg`
```ini
[game_server]
port = 8080
thread_count = 4

[channel_server]
host = 127.0.0.1
port = 9090

[database]
path = gameserver.db
```

---

## 잔여/개선 필요 작업

| 항목 | 상태 | 비고 |
|---|---|---|
| Redis 클라이언트 | 스텁만 구현 | `RedisClientStub`을 실제 hiredis/cpp-redis 구현체로 교체 필요 |
| LoginServer 토큰 흐름 | 부분 구현 | 개발 모드에서 빈 토큰 허용; 운영에서는 LS 토큰 필수화 필요 |
| 존 샤드 로드 밸런싱 | 뼈대만 구현 | `ZoneShardManager` 존재하나 라우팅 로직은 플레이스홀더 |
| 몬스터 AI | 기본 수준 | 단일 어그로; 경로 탐색 없음 |
| 관심 영역 브로드캐스트 | 구현 완료 | 대형 맵에 맞춘 셀 크기 튜닝 필요 |
| 랭킹 영속성 | 캐시 전용 | 랭킹 변경 시 비동기 DB 라이트백 없음 |
| 그레이스풀 셧다운 | 미구현 | `io_context::stop()` 호출하나 진행 중 DB 작업을 대기하지 않음 |

---

## Proto 패킷 참조표

| ID | 방향 | 패킷 | 목적 |
|---|---|---|---|
| 1 | C→S | `C_LOGIN` | 로그인 (이름 + 선택적 토큰) |
| 2 | S→C | `S_LOGIN` | 로그인 결과 |
| 3 | S→C | `S_ENTER_GAME` | 룸 입장 시 전체 상태 스냅샷 |
| 4 | S→C | `S_LEAVE_GAME` | 다른 플레이어에게 퇴장 알림 |
| 5 | C→S | `C_MOVE` | 클라이언트 위치 업데이트 |
| 6 | S→C | `S_MOVE` | 이동 브로드캐스트 |
| 7 | C→S | `C_ATTACK` | 대상 공격 |
| 8 | S→C | `S_ATTACK` | 공격 결과 브로드캐스트 |
| 9 | S→C | `S_HP_CHANGE` | 피해/치유 후 HP 업데이트 |
| 10 | C→S | `C_CHAT` | 채팅 메시지 |
| 11 | S→C | `S_CHAT` | 채팅 브로드캐스트 |
| 12 | S→C | `S_PLAYER_LIST` | 입장 시 전체 플레이어 목록 |
| 53 | C→S | `C_CHANNEL_LIST` | 채널 목록 요청 |
| 54 | S→C | `S_CHANNEL_LIST` | 가용성 포함 채널 목록 |
| 55 | C→S | `C_CHANNEL_MOVE` | N번 채널 이동 요청 |
| 56 | S→C | `S_CHANNEL_MOVE` | 이동 결과 (GS-B 주소 + 토큰) |
