# Protobuf 세팅 가이드 (Windows / Visual Studio)

## 1단계 — vcpkg로 Protobuf 설치

```powershell
# vcpkg가 없으면 먼저 설치
git clone https://github.com/microsoft/vcpkg.git C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat

# Protobuf 설치 (x64-windows)
C:\vcpkg\vcpkg install protobuf:x64-windows

# Visual Studio 전체 통합 (한 번만 실행)
C:\vcpkg\vcpkg integrate install
```

---

## 2단계 — .proto → C++ 코드 생성

`Proto/generate_proto.bat` 파일에서 PROTOC_PATH 경로를 확인 후 더블클릭 실행합니다.

```
Proto/
  GameProtocol.proto        ← 프로토콜 정의
  generate_proto.bat        ← 코드 생성 스크립트
  Generated/
    GameProtocol.pb.h       ← 생성됨
    GameProtocol.pb.cc      ← 생성됨
```

---

## 3단계 — 생성 파일을 프로젝트에 추가

Visual Studio에서 **GameServer 프로젝트**와 **DunmmyClient 프로젝트** 양쪽에 추가합니다.

1. 프로젝트 우클릭 → Add → Existing Item
2. `Proto/Generated/GameProtocol.pb.h` 추가
3. `Proto/Generated/GameProtocol.pb.cc` 추가

---

## 4단계 — 프로젝트 속성 설정

`GameServer` 및 `DunmmyClient` 프로젝트 우클릭 → Properties

### Include Directories (C/C++ → General)
```
C:\vcpkg\installed\x64-windows\include
```

### Library Directories (Linker → General)
```
C:\vcpkg\installed\x64-windows\lib        ← Release
C:\vcpkg\installed\x64-windows\debug\lib  ← Debug
```

### Additional Dependencies (Linker → Input)
```
libprotobuf.lib    ← Release
libprotobufd.lib   ← Debug
```

### Preprocessor Definitions (C/C++ → Preprocessor)
```
PROTOBUF_USE_DLLS   ← vcpkg DLL 빌드 시 추가
```

---

## 5단계 — pch.h 에 추가 (선택)

자주 쓰는 헤더라면 PCH에 포함해도 됩니다.

```cpp
// pch.h
#include <google/protobuf/message.h>
```

---

## 변경 요약

| 항목 | 이전 (C-style) | 이후 (Protobuf) |
|------|--------------|-----------------|
| 채팅 메시지 길이 | 고정 100 bytes | 무제한 string |
| 이름 길이 | 고정 20 bytes | 무제한 string |
| 필드 추가 시 | 양쪽 재컴파일 필수 | 하위 호환 유지 |
| 타입 안정성 | 없음 (reinterpret_cast) | 자동 타입 체크 |
| 새 패킷 ID | Protocol.h 수동 수정 | .proto에만 추가 |

### 새로 추가된 패킷

- `S_HP_CHANGE` — 공격 시 실제 데미지/HP 동기화
- `S_PLAYER_LIST` — 입장 시 기존 플레이어 목록 일괄 수신
- `S_SPAWN_MONSTER` — 몬스터 스폰 정보 (2순위 작업 준비)
- `C_MOVE`에 방향벡터(dir_x, dir_z) 추가

---

## 파일 변경 목록

```
Proto/
  GameProtocol.proto          ← NEW: 프로토콜 정의 파일
  generate_proto.bat          ← NEW: 코드 생성 스크립트
  PROTOBUF_SETUP.md           ← NEW: 이 파일

GameServer/
  ProtoPacket.h               ← NEW: 직렬화/역직렬화 헬퍼
  PacketHandler.h             ← 수정: Protobuf Make_S_* 함수 추가
  PacketHandler.cpp           ← 수정: 전면 Protobuf 교체
  GameRoom.cpp                ← 수정: 패킷 생성 Protobuf 교체 + 전투 완성

DunmmyClient/
  Protocol.h                  ← 수정: ClientProtoPacket 헬퍼로 교체
  DunmmyClient.cpp            ← 수정: Send/Recv Protobuf 교체
```
