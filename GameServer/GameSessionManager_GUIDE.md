# 🎮 GameSessionManager 완성!

**모든 게임 세션을 관리하는 매니저 클래스**

---

## 📦 제공 파일 (2개)

1. **GameSessionManager.h** - 헤더 파일
2. **GameSessionManager.cpp** - 구현 파일

---

## 💻 주요 기능

### 1. 세션 추가
```cpp
void Add(shared_ptr<GameSession> session);
```

### 2. 세션 제거
```cpp
void Remove(shared_ptr<GameSession> session);
```

### 3. 브로드캐스트 (전체 전송)
```cpp
void Broadcast(shared_ptr<GameSession> exceptSession, function<void(shared_ptr<GameSession>)> action);
```

### 4. 세션 수 조회
```cpp
int32 GetSessionCount();
```

---

## 🔧 사용 방법

### GameServer.cpp에서 초기화

```cpp
#include "GameSessionManager.h"

int main()
{
    // 매니저 초기화
    GGameSessionManager = new GameSessionManager();

    // ... 서버 로직 ...

    // 종료 시 해제
    delete GGameSessionManager;
    return 0;
}
```

---

### GameSession에서 사용

**OnConnected() - 세션 추가**
```cpp
void GameSession::OnConnected()
{
    std::cout << "[GameSession] Connected [ID: " << GetSessionId() << "]" << std::endl;
    
    // 매니저에 추가
    GGameSessionManager->Add(static_pointer_cast<GameSession>(shared_from_this()));
}
```

**OnDisconnected() - 세션 제거**
```cpp
void GameSession::OnDisconnected()
{
    std::cout << "[GameSession] Disconnected [ID: " << GetSessionId() << "]" << std::endl;

    if (_loggedIn && _playerId > 0)
    {
        // 다른 플레이어들에게 퇴장 알림
        GGameSessionManager->Broadcast(nullptr, [this](shared_ptr<GameSession> session) {
            session->SendPlayerLeave(_playerId);
        });
        
        // 매니저에서 제거
        GGameSessionManager->Remove(static_pointer_cast<GameSession>(shared_from_this()));
    }
}
```

**HandleLogin() - 입장 알림**
```cpp
void GameSession::HandleLogin(const char* name)
{
    _loggedIn = true;
    _playerId = GetSessionId();
    strcpy_s(_playerName, name);

    std::cout << "[GameSession] Login success [Name: " << _playerName << "]" << std::endl;

    // 로그인 성공 전송
    SendLoginOK(_playerId);

    // 다른 플레이어들에게 입장 알림
    GGameSessionManager->Broadcast(static_pointer_cast<GameSession>(shared_from_this()), 
        [this](shared_ptr<GameSession> session) {
            session->SendPlayerEnter(_playerId, _playerName, _x, _y, _z);
        });
}
```

**HandleMove() - 이동 브로드캐스트**
```cpp
void GameSession::HandleMove(float x, float y, float z)
{
    _x = x;
    _y = y;
    _z = z;

    std::cout << "[GameSession] Move [Player: " << _playerId 
              << ", Pos: (" << _x << ", " << _y << ", " << _z << ")]" << std::endl;

    // 모든 플레이어에게 이동 전송
    GGameSessionManager->Broadcast(nullptr, [this](shared_ptr<GameSession> session) {
        session->SendMove(_playerId, _x, _y, _z);
    });
}
```

**HandleChat() - 채팅 브로드캐스트**
```cpp
void GameSession::HandleChat(const char* message)
{
    std::cout << "[GameSession] Chat [" << _playerName << "]: " << message << std::endl;

    // 모든 플레이어에게 채팅 전송
    GGameSessionManager->Broadcast(nullptr, [this, message](shared_ptr<GameSession> session) {
        session->SendChat(_playerId, _playerName, message);
    });
}
```

---

## 🎯 클래스 구조

### GameSessionManager.h

```cpp
#pragma once

class GameSession;

class GameSessionManager
{
public:
    GameSessionManager() = default;
    ~GameSessionManager() = default;

    void Add(shared_ptr<GameSession> session);
    void Remove(shared_ptr<GameSession> session);
    void Broadcast(shared_ptr<GameSession> exceptSession, 
                   function<void(shared_ptr<GameSession>)> action);

    int32 GetSessionCount();

private:
    USE_LOCK;  // Lock _locks[1];
    set<shared_ptr<GameSession>> _sessions;
};

extern GameSessionManager* GGameSessionManager;
```

---

### GameSessionManager.cpp

```cpp
#include "pch.h"
#include "GameSessionManager.h"
#include "GameSession.h"

GameSessionManager* GGameSessionManager = nullptr;

void GameSessionManager::Add(shared_ptr<GameSession> session)
{
    WRITE_LOCK;  // 쓰기 잠금
    _sessions.insert(session);
}

void GameSessionManager::Remove(shared_ptr<GameSession> session)
{
    WRITE_LOCK;  // 쓰기 잠금
    _sessions.erase(session);
}

void GameSessionManager::Broadcast(shared_ptr<GameSession> exceptSession, 
                                    function<void(shared_ptr<GameSession>)> action)
{
    READ_LOCK;  // 읽기 잠금

    for (auto& session : _sessions)
    {
        if (session == exceptSession)
            continue;

        action(session);
    }
}

int32 GameSessionManager::GetSessionCount()
{
    READ_LOCK;  // 읽기 잠금
    return static_cast<int32>(_sessions.size());
}
```

---

## 📁 프로젝트에 추가

### Visual Studio

```
1. GameServer 프로젝트 우클릭
2. Add → Existing Item...
3. GameSessionManager.h 추가
4. GameSessionManager.cpp 추가
```

---

## 🔍 주요 메서드 설명

### Add()
```cpp
void Add(shared_ptr<GameSession> session);
```
- 새 세션을 매니저에 추가
- WRITE_LOCK으로 스레드 안전성 보장
- OnConnected()에서 호출

---

### Remove()
```cpp
void Remove(shared_ptr<GameSession> session);
```
- 세션을 매니저에서 제거
- WRITE_LOCK으로 스레드 안전성 보장
- OnDisconnected()에서 호출

---

### Broadcast()
```cpp
void Broadcast(shared_ptr<GameSession> exceptSession, 
               function<void(shared_ptr<GameSession>)> action);
```

**매개변수:**
- `exceptSession`: 제외할 세션 (자기 자신 제외 시)
- `action`: 각 세션에 실행할 람다 함수

**예제 1: 자신 제외하고 전송**
```cpp
GGameSessionManager->Broadcast(
    static_pointer_cast<GameSession>(shared_from_this()), 
    [this](shared_ptr<GameSession> session) {
        session->SendPlayerEnter(_playerId, _playerName, _x, _y, _z);
    }
);
```

**예제 2: 모두에게 전송**
```cpp
GGameSessionManager->Broadcast(
    nullptr,  // 제외 없음
    [this](shared_ptr<GameSession> session) {
        session->SendMove(_playerId, _x, _y, _z);
    }
);
```

---

### GetSessionCount()
```cpp
int32 GetSessionCount();
```
- 현재 접속 중인 세션 수 반환
- READ_LOCK으로 스레드 안전성 보장
- 통계 출력에 사용

**예제:**
```cpp
int32 count = GGameSessionManager->GetSessionCount();
std::cout << "[Stats] Active Sessions: " << count << std::endl;
```

---

## 🎮 실전 예제

### 플레이어 입장 처리

```cpp
void GameSession::HandleLogin(const char* name)
{
    _loggedIn = true;
    _playerId = GetSessionId();
    strcpy_s(_playerName, name);

    // 1. 자신에게 로그인 성공 전송
    SendLoginOK(_playerId);

    // 2. 기존 플레이어들에게 내 정보 전송
    GGameSessionManager->Broadcast(
        static_pointer_cast<GameSession>(shared_from_this()), 
        [this](shared_ptr<GameSession> session) {
            session->SendPlayerEnter(_playerId, _playerName, _x, _y, _z);
        }
    );

    // 3. 나에게 기존 플레이어들 정보 전송
    GGameSessionManager->Broadcast(
        nullptr,
        [this](shared_ptr<GameSession> session) {
            if (session->GetPlayerId() != _playerId && session->IsLoggedIn()) {
                SendPlayerEnter(
                    session->GetPlayerId(), 
                    session->GetPlayerName(), 
                    session->GetX(), 
                    session->GetY(), 
                    session->GetZ()
                );
            }
        }
    );
}
```

---

### 플레이어 이동 처리

```cpp
void GameSession::HandleMove(float x, float y, float z)
{
    _x = x;
    _y = y;
    _z = z;

    // 모든 플레이어에게 이동 알림
    GGameSessionManager->Broadcast(nullptr, [this](shared_ptr<GameSession> session) {
        session->SendMove(_playerId, _x, _y, _z);
    });
}
```

---

### 플레이어 퇴장 처리

```cpp
void GameSession::OnDisconnected()
{
    if (_loggedIn && _playerId > 0)
    {
        // 다른 플레이어들에게 퇴장 알림
        GGameSessionManager->Broadcast(nullptr, [this](shared_ptr<GameSession> session) {
            session->SendPlayerLeave(_playerId);
        });
        
        // 매니저에서 제거
        GGameSessionManager->Remove(static_pointer_cast<GameSession>(shared_from_this()));
    }
}
```

---

## 🔒 스레드 안전성

### USE_LOCK 매크로
```cpp
USE_LOCK;  // Lock _locks[1];
```

### WRITE_LOCK
```cpp
WRITE_LOCK;  // WriteLockGuard writeLockGuard_0(_locks[0], typeid(this).name());
```
- Add(), Remove()에서 사용
- 쓰기 작업 (추가/삭제)

### READ_LOCK
```cpp
READ_LOCK;  // ReadLockGuard readLockGuard_0(_locks[0], typeid(this).name());
```
- Broadcast(), GetSessionCount()에서 사용
- 읽기 작업 (조회)

---

## ✅ 체크리스트

프로젝트에 추가 확인:

- [ ] GameSessionManager.h 추가
- [ ] GameSessionManager.cpp 추가
- [ ] GameServer.cpp에서 초기화
- [ ] GameSession.h에서 include
- [ ] OnConnected()에서 Add() 호출
- [ ] OnDisconnected()에서 Remove() 호출
- [ ] 빌드 성공

---

## 🎉 완성!

**GameSessionManager 구현 완료!**

- ✅ 세션 추가/제거
- ✅ 브로드캐스트
- ✅ 세션 수 조회
- ✅ 스레드 안전
- ✅ 멀티플레이어 지원

**이제 완벽한 멀티플레이어 세션 관리!** 🚀
