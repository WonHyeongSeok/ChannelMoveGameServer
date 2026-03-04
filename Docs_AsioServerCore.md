# AsioServerCore — 아키텍처 및 구현 가이드

## 개요

AsioServerCore는 세 서버 프로젝트(LoginServer, GameServer, ChannelServer) 모두가 공유하는 **정적 라이브러리**입니다. 네트워킹 기반, 메모리 관리, 스레드 유틸리티, 락 프리미티브, 잡 큐 인프라를 제공하여 각 서버가 그 위에 게임 특화 로직만 작성할 수 있게 합니다.

---

## 디렉토리: `AsioServerCore/`

### 네트워킹 레이어

| 파일 | 역할 |
|---|---|
| `BaseSession.cpp/.h` | 모든 세션의 베이스 클래스; `boost::asio::ip::tcp::socket` 소유; 비동기 읽기/쓰기 루프 구동 |
| `PacketSession.cpp/.h` | `BaseSession` 확장; 원시 바이트를 `ReceiveBuffer`에 누적, 완전한 패킷으로 재조립, 가상 `OnRecvPacket` 호출 |
| `PacketProtocol.h` | `PacketHeader { uint16 size; uint16 id; }` 정의 — 모든 패킷 앞에 붙는 4바이트 프레이밍 헤더 |
| `ReceiveBuffer.cpp/.h` | 읽기/쓰기 커서를 가진 원형 수신 버퍼; 부분 패킷 재조립 처리 |
| `SendBuffer.cpp/.h` | 참조 카운트 기반, 풀에서 관리되는 송신 버퍼; 송신당 힙 할당 회피 |
| `Listener.cpp/.h` | `async_accept`로 수신 TCP 연결을 수락; 연결당 새 세션 생성 |
| `BaseService.cpp/.h` | 추상 서비스 베이스; `io_context`, 스레드 풀, `Listener` 관리 |
| `NetAddress.cpp/.h` | `boost::asio::ip::tcp::endpoint` 래퍼 |

### 메모리 및 오브젝트 풀

| 파일 | 역할 |
|---|---|
| `Memory.cpp/.h` | 글로벌 알로케이터; 소형 할당을 `MemoryPool`로 라우팅 |
| `MemoryPool.cpp/.h` | 크기 클래스별 프리리스트 풀; 스레드 로컬 캐시 레이어 |
| `ObjectPool.h` | 게임 오브젝트(Player, Monster 등)용 타입 풀 템플릿 |
| `Allocator.cpp/.h` | `operator new/delete`를 오버라이드하여 `Memory` 서브시스템 사용 |
| `RefCounting.cpp/.h` | `UseCount` CRTP 베이스; 침입형 참조 카운팅 제공 |

### 스레딩 및 잡 시스템

| 파일 | 역할 |
|---|---|
| `ThreadManager.cpp/.h` | 모든 워커 스레드 관리 및 명명; 활성 수 추적 |
| `CoreTLS.cpp/.h` | `threadId`, `LockStack`(데드락 감지)을 위한 스레드 로컬 스토리지 |
| `Job.cpp/.h` | `std::function`을 스케줄 가능한 작업 단위로 래핑 |
| `JobQueue.cpp/.h` | MPSC 락프리 잡 큐; 각 `GameRoom`이 상속; 크로스 스레드 호출은 `DoAsync()` 사용 |
| `JobTimer.cpp/.h` | 타이머 기반 잡 스케줄링 (틱 매니저 및 주기 작업에 사용) |
| `GlobalQueue.cpp/.h` | 글로벌 크로스룸 잡 디스패처 |
| `LockQueue.cpp/.h` | 성능 비크리티컬 경로용 뮤텍스 기반 단순 큐 |

### 락 및 데드락 감지

| 파일 | 역할 |
|---|---|
| `Lock.cpp/.h` | `ReadWriteLock` (리더-라이터 락); `ReadLockGuard` / `WriteLockGuard` RAII 래퍼 |
| `DeadLockProfiler.cpp/.h` | 락 획득 순서 기록; 런타임 사이클 감지 시 어서트; 데드락을 운영 전에 테스트 단계에서 발견 |
| `CoreMacro.h` | `READ_LOCK`, `WRITE_LOCK`, `USE_LOCK`, `CRASH`, `ASSERT_CRASH` 매크로 |

### 유틸리티

| 파일 | 역할 |
|---|---|
| `Types.h` | 타입 정의: `int8`, `int16`, `int32`, `int64`, `uint8` … `uint64`, `BYTE` |
| `Container.h` | 풀 알로케이터를 사용하는 STL 컨테이너 별칭 |
| `TypeCast.h` | `nullptr` 가드 포함 안전한 `static_pointer_cast` 헬퍼 |
| `BufferReader/.Writer` | 바이너리 직렬화 헬퍼 (protobuf 마이그레이션 이전 사용) |
| `CoreGlobal.cpp/.h` | 엔진 싱글톤 초기화: `GSendBufferManager` |

---

## 핵심 설계 패턴

### 패킷 프레이밍
모든 패킷 = `PacketHeader (4바이트)` + `protobuf 본문 (가변 길이)`.
`PacketSession`은 `header.size` 바이트가 확보될 때까지 바이트를 누적한 후 `OnRecvPacket`을 호출합니다.

### 제로 카피 송신
`SendBuffer`는 참조 카운트됩니다. 여러 세션이 브로드캐스트를 위해 동일한 버퍼를 복사 없이 공유할 수 있습니다. 마지막 참조가 소멸되면 버퍼가 풀에 반환됩니다.

### JobQueue / DoAsync
게임 상태 변경은 항상 소유 `JobQueue`(룸당 하나) 위에서 일어납니다.
크로스 스레드 호출은 다음과 같이 사용합니다:
```cpp
room->DoAsync(&GameRoom::HandleMove, playerId, x, y, z);
// 동치: room->Push(bind(HandleMove, room, playerId, x, y, z));
```
이렇게 하면 게임 로직에 대한 호출별 락 없이 네트워크 스레드를 자유롭게 유지할 수 있습니다.

### 락 순서 (DeadLockProfiler)
모든 `Lock`은 `DeadLockProfiler`에 등록됩니다. 획득 순서가 스레드별로 기록되고 사이클을 검사합니다. 위반 시 디버그 빌드에서 즉시 서버가 크래시되어 데드락을 조기에 발견할 수 있습니다.

---

## 빌드 참고사항
- AsioServerCore는 **정적 라이브러리** (`.lib`)로 컴파일됩니다.
- 세 서버 프로젝트 모두 이를 링크하며 `CorePch.h`를 프리컴파일드 헤더 루트로 포함합니다.
- Boost.Asio는 헤더 전용; Linux에서는 `boost_system`을 링크합니다.
- Windows: `ws2_32.lib`와 `mswsock.lib`가 필수 링크 의존성입니다.
