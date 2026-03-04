# ChannelServer — 아키텍처 및 구현 가이드

## 개요

ChannelServer는 클라이언트(GameServer 경유)와 여러 GameServer 인스턴스 사이에 위치하는 **경량 브로커 / 로드밸런서**입니다. 주요 책임은 다음과 같습니다:

1. 연결된 GameServer(채널)의 목록과 현재 플레이어 수를 실시간으로 유지.
2. GameServer가 전달하는 채널 목록 쿼리 처리 및 응답.
3. 크로스서버 플레이어 이동(채널 이동) 조율:
   - 일회용 인증 토큰 발급.
   - 목적지 GameServer(GS-B)에 서버 간 패킷으로 알림.
   - 소스 GameServer(GS-A)에 GS-B의 공개 주소와 토큰 응답.

ChannelServer는 **클라이언트 연결을 직접 처리하지 않습니다**. 모든 통신은 GameServer ↔ ChannelServer(TCP, 서버 간) 방식입니다.

---

## 디렉토리: `ChannelServer/`

| 파일 | 역할 |
|---|---|
| `ChannelServer.cpp` | 진입점; `channel_server.cfg` 읽기; GS 연결용 리스너 시작 |
| `ChannelSession.cpp/.h` | GS별 인바운드 세션; `C_CHANNEL_LIST`, `C_CHANNEL_MOVE` 수신; `S_CHANNEL_LIST`, `S_CHANNEL_MOVE`, `CS_MOVE_NOTIFY` 송신 |
| `ChannelManager.cpp/.h` | 연결된 모든 GameServer의 레지스트리: ID, IP, 포트, 플레이어 수, 가용성 플래그 |
| `ChannelPacketHandler.cpp/.h` | 채널 서버 측 패킷 무상태 디스패처 |
| `pch.h` | 프리컴파일드 헤더; `CorePch.h`, `PacketProtocol.h`, protobuf 헤더 포함 |

---

## 핵심 설계 패턴

### GameServer 등록
GameServer 프로세스 시작 시 ChannelServer에 연결하여 자신의 `server_id`, 공개 `ip`, `port`, `max_players`를 포함한 등록 패킷을 전송합니다. ChannelServer는 `ChannelManager`에 `ChannelInfo` 항목을 삽입합니다.

### 채널 목록 쿼리 흐름
```
클라이언트 --C_CHANNEL_LIST--> GS-A
GS-A  --전달----------------> ChannelServer::ChannelSession
ChannelServer가 S_CHANNEL_LIST 구성 (모든 채널, 플레이어 수, 가용성 플래그)
ChannelServer ----응답---------> GS-A
GS-A  --S_CHANNEL_LIST-------> 클라이언트
```

### 채널 이동 흐름
```
클라이언트 --C_CHANNEL_MOVE (target_server_id=2)--> GS-A
GS-A  [플레이어를 Redis에 저장 후 전달]-----------> ChannelServer

ChannelServer:
  1. 목적지 서버 ID 유효성 검사
  2. 일회용 인증 토큰 생성
  3. GS-B(목적지)에 CS_MOVE_NOTIFY 전송 {playerId, token}
  4. GS-A에 S_CHANNEL_MOVE 전송 {success, GS-B ip, port, token}

GS-A  --S_CHANNEL_MOVE--> 클라이언트  (클라이언트가 접속 목적지 정보 수령)
클라이언트가 GS-A와 연결 해제 후 GS-B에 접속, 토큰과 함께 C_LOGIN 전송
```

### ChannelInfo 구조체
```cpp
struct ChannelInfo {
    uint32_t serverId;
    string   ip;
    uint16_t port;
    int      currentPlayers;
    int      maxPlayers;
    bool     available;   // currentPlayers < maxPlayers
};
```

---

## 설정 파일 — `channel_server.cfg`
```ini
[channel_server]
port = 9090

[logging]
level = info
```

---

## 패킷 참조표 (ChannelServer 전용)

| 방향 | 패킷 | 목적 |
|---|---|---|
| GS → CS | `C_CHANNEL_LIST` (전달) | 전체 채널 목록 요청 |
| CS → GS | `S_CHANNEL_LIST` | 플레이어 수와 가용성 포함 채널 목록 |
| GS → CS | `C_CHANNEL_MOVE` (전달) | 목적지 서버로의 이동 요청 |
| CS → GS-B | `CS_MOVE_NOTIFY` | 목적지 GS에 입장 예정 플레이어 + 토큰 알림 |
| CS → GS-A | `S_CHANNEL_MOVE` | 결과: 성공 플래그, GS-B 주소, 일회용 토큰 |

---

## 잔여/개선 필요 작업

| 항목 | 상태 | 비고 |
|---|---|---|
| GS 하트비트 / 헬스체크 | 미구현 | CS는 GS가 하트비트 전송을 중단하면 목록에서 제거해야 함 |
| 토큰 영속성 | 메모리 전용 | CS 재시작 시 토큰 소실; Redis 기반 토큰 저장소 도입 고려 |
| GS 자동 등록/해제 | 수동 | GS가 시작 시 등록, 종료 시 그레이스풀 연결 해제로 자동 제거되어야 함 |
| 로드 밸런싱 전략 | 라운드로빈/최초 가용 | 최소 부하 또는 플레이어 친화성 라우팅 추가 가능 |
| GS ↔ CS 간 TLS | 미구현 | 서버 간 트래픽이 현재 평문 전송 |
| 관리자 API | 미구현 | 런타임에 채널 상태를 조회할 수 있는 HTTP 엔드포인트 |
