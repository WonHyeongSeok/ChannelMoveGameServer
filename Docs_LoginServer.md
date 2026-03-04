# LoginServer — 아키텍처 및 구현 가이드

## 개요

LoginServer는 **인증 게이트웨이**입니다. 클라이언트가 가장 먼저 접속하는 서버이며, 주요 역할은 다음과 같습니다:

1. 클라이언트 연결을 수락하고 자격증명(아이디/비밀번호 또는 게스트 로그인)을 검증.
2. 인증 성공 시 단기 인증 토큰 발급.
3. 토큰과 함께 이용 가능한 GameServer의 주소를 응답.
4. 클라이언트는 LoginServer와 연결을 끊고, 해당 토큰을 사용해 GameServer에 접속.

LoginServer는 토큰 발급 이후 **의도적으로 무상태(stateless)**를 유지합니다 — 진행 중인 게임플레이를 추적하지 않습니다.

---

## 디렉토리: `LoginServer/`

| 파일 | 역할 |
|---|---|
| `LoginServer.cpp` | 진입점; 설정 읽기; 리스너 시작 |
| `LoginSession.cpp/.h` | 클라이언트별 세션; `C_LOGIN` 처리, 토큰 발급, GS 주소 포함 `S_LOGIN` 송신 |
| `LoginPacketHandler.cpp/.h` | 로그인 측 패킷 디스패처 |
| `LSAuthManager.cpp/.h` | 자격증명 검증(사용자 테이블 조회) 및 GS 측 `AuthTokenManager`를 통한 토큰 발급 |
| `pch.h` | 프리컴파일드 헤더 |

---

## 핵심 설계 패턴

### 로그인 흐름
```
클라이언트  --C_LOGIN (이름, 비밀번호/게스트)--> LoginServer
LoginServer:
  1. LSAuthManager::Validate(name, password)
  2. AuthTokenManager::IssueToken(playerId, name, ttl=60)
  3. GameServer 선택 (최소 부하 또는 라운드로빈)
LoginServer --S_LOGIN (success, token, GS ip, GS port)--> 클라이언트
클라이언트가 LS와 연결 해제, GS에 접속
클라이언트 --C_LOGIN (name, token)--> GameServer
GameServer::AuthTokenManager::ConsumeToken(token)  → 검증, 일회용 소비
```

### 토큰 구분 규칙
- LoginServer는 `IssueToken(playerId, playerName)` 호출 → `playerName`이 비어있지 않음.
- GameServer `HandleLogin`에서 확인: `playerName`이 **비어있지 않으면** → 일반 로그인 (DB에서 로드).
- `playerName`이 **비어있으면** → 채널 이동 토큰 (Redis에서 로드).

---

## 설정 파일

```ini
[login_server]
port = 7070

[game_server]
host = 127.0.0.1
port = 8080
```

---

## 패킷 참조표

| 방향 | 패킷 | 목적 |
|---|---|---|
| C → LS | `C_LOGIN` | 자격증명 전송 |
| LS → C | `S_LOGIN` | 인증 결과 + GS 주소 + 토큰 |

---

## 잔여/개선 필요 작업

| 항목 | 상태 | 비고 |
|---|---|---|
| 실제 자격증명 DB | 미구현 | `LSAuthManager`가 스텁; DB에 사용자 테이블 필요 |
| 복수 GS 로드 밸런싱 | 스텁 | 현재 단일 GS 주소 하드코딩 |
| 토큰 GS 전달 | 미연결 | LS가 토큰 발급 후 GS에 별도 알림 없음; Redis 공유 토큰 저장소 또는 LS→GS 알림 필요 |
| 비밀번호 해싱 | 미구현 | 운영 환경에서는 bcrypt/argon2 사용 필요 |
| 레이트 리미팅 / 브루트포스 방어 | 미구현 | 시도 횟수 카운터나 IP 차단 없음 |
| HTTPS/TLS | 미구현 | 현재 구현에서 자격증명이 TCP 평문으로 전송 |
