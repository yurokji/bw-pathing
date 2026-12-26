# bw-pathing 계획

이어 작업하는 사람(또는 다음 세션)은 이 파일부터 읽으면 됩니다.

## 한 줄

브루드워 지상 유닛의 경로추종 **두 가지를 나란히 놓고 비교**한다.

- **Original** — 원작 그대로.
- **Flow** — 원작이 쓸 수 없던 전역 사전계산(맵 전체 비용장)을 쓰고, 물 흐르듯 걷는 추종.

모드는 이 둘뿐이다. 같은 맵, 같은 유닛, 같은 명령을 두 모드에 주고 화면(창 두 개)과 수치(`flowbench`)로 본다. 원작 쪽은 OpenBW가 실제로 들고 있는 **점 목록·이동 상태**를 화면에 그려 보여 준다.

콘텐츠 목적: 너드 유튜브 / 해설. 원작 화보가 아니라 **엔진이 한 일**이 주인공이다.

인게임 마우스·단축키·패킷 표는 [play-ui.md](play-ui.md). 코드 전에 그 맵핑을 검토한다.

## 루트는 `bw-pathing` 하나

`dev` 바로 아래에 흩어져 있던 실행 폴더와 예전 업스트림 클론은 이 루트 안으로 옮겼다. 빌드가 보는 엔진은 `openbw\`, BWAPI는 `bwapi\` 서브모듈이다. `_upstream\` 은 그 포크와 같은 커밋의 업스트림 복제본이고, CMake가 보지 않는다.

| 경로 | 역할 | Git |
|------|------|-----|
| `bw-pathing` | 프로젝트 루트 | `yurokji/bw-pathing` |
| `openbw` | 엔진 서브모듈 | `yurokji/openbw` ← fork of OpenBW/openbw, `master` |
| `bwapi` | BWAPI 서브모듈 | `yurokji/bwapi` ← fork of OpenBW/bwapi, `develop-openbw` |
| `bwapi-run` | 실행 전용 (MPQ, 맵, ini, 런처 cwd) | **gitignore. 커밋 금지** |
| `_upstream/openbw` | 예전 업스트림 클론 | gitignore. 빌드에 안 씀 |
| `_upstream/bwapi` | 예전 업스트림 클론 | gitignore. 빌드에 안 씀 |

CMake 방향은 그대로다. `bwapi`가 `openbw`를 `-DOPENBW_DIR=openbw` 로 가리킨다 (저장소 루트에서 실행할 때의 경로). `openbw` 안에 `bwapi`를 넣지 않는다.

## 하지 말 것

- `*.mpq`, 공식 `maps/*.scm|scx` 를 GitHub에 올리지 않는다.
- `StarCraft.mpq` / `BroodWar.mpq`(리마스터, 각 ~500MB)는 OpenBW 기본 로더가 안 쓴다. `bwapi-run`에 있어도 되지만 커밋하지 않는다.
- 고해상 인게임 화면을 손대지 않고 화보처럼 쓰지 않는다. 오버레이(화살표, 상태, 다음 점)가 주인공이다.

OpenBW가 찾는 MPQ 이름 (작업 디렉터리):

- `StarDat.mpq`
- `BrooDat.mpq`
- `Patch_rt.mpq`

이미 `bwapi-run` 에 세 파일과 `maps\(4)Lost Temple.scm`, `bwapi-data\bwapi.ini` 가 있다.

## 엔진이 하는 일 (요약)

자세한 조건·루프·시계는 `docs/path-follow-explained.html` 을 브라우저로 연다. 용어는 그 문서와 같다.

세 층이 분리되어 있다.

1. **명령** — 우클릭 목적지. 도착 여부만 본다.
2. **탐색** — 지금 위치 → 목적지. 먼 길(리전 A*) + 가까운 길(컨투어 A*). 기본은 **땅 + 서 있는 유닛**만. 걸어가는 아군은 없다.
3. **몸** — 다음 점을 향해 한 걸음. 쿵해야 남을 본다.

Flow 모드는 2와 3을 함께 바꾼다 (아래 추종 모드 절). 1과 몸의 물리 규칙(크기·속도·회전 속도·지형 충돌·유닛끼리 겹치지 않음)은 그대로다. 대전에서는 플레이어마다 자기가 본 것만 쓰고, 남의 유닛을 움직이지 않는다.

추종 중에는 우회가 없다. 30프레임마다 “정찰”은 길을 다시 안 짠다.

쿵 이후 (위에서 답이 나면 아래는 안 봄):

1. 목적지 유닛과 이미 겹침 → 도착 처리
2. 목적지에 가면 박은 몸과 겹침 → 도착 처리 또는 땅만 다시 짜기
3. 다음 점은 비어 있음 → 이동 중이면 기다림 / 옆 칸이면 옆걸음 / 없으면 그 한 마리를 넣고 다시 짜기
4. 다음 점도 막힘 → 땅만 다시 짜기
5. 아직 미정 → 마지막 방향이 비슷하면 기다림, 아니면 움직이는 것 전부 넣고 다시 짜기

시계:

- 기다림: 막힘 카운터 25 ≈ 1초 (점 목록 유지)
- 옆걸음 성공 후: 점 목록의 나이 150 ≈ 6.25초일 때만 목록 폐기. **잘 걸어가면 이 시계를 안 본다. 옆걸음 시작 시각이 아니다.**
- 실패 후: 카운터 10→20 ≈ 0.4초, 탐색 **한 번**, 또 실패하면 도착 처리(그 자리에 멈춤)

핵심 코드:

- 디스패치: `openbw/bwgame.h` `execute_movement` (~12159)
- 추종: `movement_UM_FollowPath` (~11530). 맨 앞에서 Flow 유닛이면 `flow_follow`로 넘긴다
- 쿵 분기: `movement_UM_FixCollision` (~11814)
- 점 목록: `path_progress` / `pathfinder_find` (~10831, ~10786)
- 걸어가는 아군 무시: `pathfinder_unit_can_collide_with` (~9458)
- Flow 모드: `overlay/flow/flow_engine.inl` (`bwgame.h` ~10783에서 include)
- 상태 enum: `openbw/bwenums.h` `movement_states`, `bwapi/bwapi/BWAPI/Source/BW/UnitMovementState.h`

## 추종 모드 — 두 개

설계와 측정 결과: `docs/superpowers/specs/2026-12-20-flow-follow-design.md`. 인게임 키·HUD는 `overlay/README.md`.

| Id | 이름 | 동작 |
|---|---|---|
| 0 | Original | 원작 `UM_FollowPath` / `UM_FixCollision`. **기본값**. 손대지 않는다 |
| 1 | Flow | 플레이어·유닛 크기별 "설 수 있는 칸" 격자 + 목적지별 맵 전체 비용장(부대 공유) + 매 프레임 방향 선택 + 도착 자리 배정 |

두 모드에서 같은 것: 유닛 크기, 최고 속도·가속, 회전 속도, 지형 충돌, 유닛끼리 겹치지 않는 규칙. Flow에 겹침 허용이나 밀어내기는 없다.

대전 규칙 (설계 문서 "대전 규칙"): 길을 비켜 달라는 요청은 같은 플레이어의 유닛에게만 간다. 플레이어는 지형, 자기 유닛, 자기가 본 건물, 지금 화면에 보이는 남의 유닛의 위치와 움직임만 쓴다. 남의 유닛과 통로에서 마주치면 지형이 주는 자리가 좁은 쪽, 그다음은 번호가 낮은 플레이어가 먼저 간다.

Flow가 적용되는 유닛: 지상 전투 유닛이 **지점**으로 이동할 때 (이동, 공격 이동, 순찰). 일꾼, 건물, 유닛을 쫓는 이동은 Original로 걷는다.

- **F6** — `0 orig` / `1 flow` 순환. 선택 중이면 그 유닛에 적용.
- 명령을 낼 때 전역 모드를 상속. 한 번도 지정하지 않은 유닛은 Original.
- `BW_PATHING_FOLLOW_MODE=0|1` 로 연 창은 그 모드로 고정 (`run-lost-temple --mode`, `--compare`).

코드:

| 파일 | 내용 |
|---|---|
| `overlay/follow/follow_mode.h` | 모드 id, 이름, 색 |
| `overlay/flow/flow_grid.h` | 설 수 있는 칸, 벽 거리, 연결 성분, 직선 보행 검사 |
| `overlay/flow/flow_field.h` | 목적지까지의 비용장 (Dial Dijkstra) |
| `overlay/flow/flow_steer.h` | 프레임별 방향 선택, 닿기까지 시간, 길 요청 영역 |
| `overlay/flow/flow_detour.h` | 서 있는 유닛을 정확한 상자로 놓고 돌아가는 국소 계획, 주차 자리 탐색 |
| `overlay/flow/flow_engine.inl` | 엔진 연결: 대전 규칙, 격자·비용장 관리, 통행 우선권, 길 비켜 주기, 마주 오는 흐름 피하기, 주차, 한 걸음 |
| `overlay/bench/flowbench.cpp` | 두 모드 수치 비교, 규칙 검사, 쌍 검사 |
| `overlay/bench/incomebench.cpp` | 일꾼 수별 미네랄 수입 (계산은 `income_math.h`, `test_income.cpp`에서 검사) |

테스트는 `PathOverlayTests` 하나다 (`overlay/tests/`). Flow의 헤더 네 개는 엔진 없이 `test_flow.cpp`에서 검사한다. 엔진에 붙은 동작(도착 수, 시간)은 `flowbench`가 본다.

## 시각화 — 구현됨 (T2–T4). T5가 빌드·런처를 확인함

점 목록은 OpenBW UI가 `unit_t::path`를 직접 그린다 (`play_draw_path_overlay`). `BW::Unit` 스냅샷 접근자도 OpenBWData에 있다. 공식 `UnitInterface` 가상함수는 추가하지 않았다.

| 그릴 것 | 데이터 | 상태 |
|--------|--------|------|
| 충돌 상자 | 위치 + 유닛 크기 | OpenBW UI, 상태 색 |
| 목적지 선 | `move_target` | 점선 + 끝 X |
| 상태 이름 | `movement_state` | 말풍선 한글 캡션. Windows `나눔고딕` TTF (`overlay/play_ttf.h`). 5x7은 한글 없음 |
| 다음 점, 가까운 점들 | `path->next`, `short_path` | 구간 선, 다음 점 큰 원+화살, S/E |
| 먼 리전 중심 | `long_path` | 흐린 다이아몬드 |
| 막힘 숫자 | `pathing_collision_counter` | 상자 옆 |
| 이전 경로 | `creation_frame` 스냅샷 | 회색 점선. 키 `O` 토글 |
| Flow 격자 | 선택 유닛 크기의 설 수 있는 칸 | 흰 테두리 + 왼쪽 위 `FLOW` |

Flow 유닛은 점 목록이 없다. 경로는 지금 향하는 조준점 하나로 그려진다.

로스트템플 재현: 8시 프로토스 드라군 24기 → 12시 본진 언덕 우클릭. 선택해야 경로가 보인다.

## 빌드·실행

로컬 런타임은 루트의 `bwapi-run` 이다. git에는 넣지 않는다.

```
bwapi-run\
  StarDat.mpq
  BrooDat.mpq
  Patch_rt.mpq
  maps\(4)Lost Temple.scm
  bwapi-data\bwapi.ini          (LAN 봇용, 건드리지 말 것)
  bwapi-data\bwapi-human.ini    (Linux/WSL)
  bwapi-data\bwapi-overlay.ini  (Windows 휴먼 플레이, 저장소 밖)
  BWAPILauncher                 (Linux ELF, Windows에서 실행 안 됨)
  BWAPILauncher.exe             (MinGW PE — 이걸 씀)
  libBWAPI.dll
  libOpenBWData.dll
  bwapi-data\AI\PathOverlay.dll
```

빌드 (PATH에 `C:\msys64\mingw64\bin` 필요, SDL2 포함):

```
cmake -S bwapi -B bwapi/build -DCMAKE_BUILD_TYPE=Release -DOPENBW_DIR="%CD%\openbw" -DOPENBW_ENABLE_UI=1 -G Ninja -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build bwapi/build --config Release
```

Windows 실행 (cwd = `bwapi-run`). `enemy_count = 0` 이면 상대가 없어 밀리 승리가 바로 나고 창이 닫힌다.

```
copy bwapi\build\bin\BWAPILauncher.exe bwapi-run\
copy bwapi\build\bin\libBWAPI.dll bwapi-run\
copy bwapi\build\bin\libOpenBWData.dll bwapi-run\
:: PathOverlay.dll 은 빌드 POST_BUILD 가 bwapi-run\bwapi-data\AI 로 복사

set PATH=C:\msys64\mingw64\bin;%PATH%
set OPENBW_MPQ_PATH=%CD%\bwapi-run
set BWAPI_CONFIG_INI=%CD%\bwapi-run\bwapi-data\bwapi-overlay.ini
cd /d bwapi-run
BWAPILauncher.exe
```

ini 키는 `overlay/bwapi-overlay.ini.example` (`ai = PathOverlay.dll`, Lost Temple, Protoss, `enemy_count = 1`).

시나리오 (빌드오더 생략): `.\run-lost-temple.cmd --scenario 8to12`

8시에 가까운 스타트(로스트템플 4스타트면 서쪽)에 넥서스·프로브 + 파일런 8·게이트 3·드라군 24. 상대 없음. 이동은 직접 우클릭. F9 = 미네랄/가스/서플라이 무제한 토글 (기본 꺼짐).

두 모드 비교:

```
.\run-lost-temple.cmd --compare            창 두 개. 왼쪽 Original, 오른쪽 Flow. 입력은 양쪽에 똑같이 들어간다
.\run-lost-temple.cmd --compare --auto     12시 스타트로 자동 이동, 끝나면 화면에 도착 수와 프레임
.\run-lost-temple.cmd --compare --auto --squads 8    드라군 여덟 부대 (1~8, 기본 2)
.\run-lost-temple.cmd --scenario 8to12 --mode 1    창 하나, Flow 고정
bwapi\build\bin\flowbench.exe bwapi-run bwapi-run\maps --maps all --seeds 2 --csv out.csv
```

`flowbench`는 BWAPI도 창도 없이 엔진만 돌린다. 시나리오 그룹(`--scen base|versus|large|units|orders|stress`), 쌍 검사(`--check`), 열의 뜻은 `overlay/README.md`.

`run-human.sh` 는 Linux/WSL 용.

## Git 작업 방식

엔진을 고치면 `openbw` 서브모듈에서 커밋·푸시 (`yurokji/openbw`).  
BWAPI를 고치면 `bwapi` 서브모듈에서 커밋·푸시 (`yurokji/bwapi`).  
부모는 서브모듈 포인터 + `overlay/` + `docs/` 만 커밋.

업스트림을 당기려면 각 서브모듈에:

```
git remote add upstream https://github.com/OpenBW/openbw.git   # openbw 쪽
git remote add upstream https://github.com/OpenBW/bwapi.git    # bwapi 쪽
```

## 다음 세션 체크리스트

이미 동작 (코드 + 테스트 + 창 없는 실행):

- `bwapi/build/bin/PathOverlayTests.exe` 전부 통과
- `flowbench` 전 맵: 한 플레이어 10개 시나리오(시드 5개), 두 플레이어, 다른 유닛, 다른 명령과 싸움, 네 플레이어. 매 프레임 규칙 검사와 쌍 검사(다른 플레이어의 정보를 쓰지 않는가, 게임 상태를 복사해도 똑같이 이어지는가) 포함. 결과 표는 설계 문서에 있다
- 런처 경로(BWAPI + PathOverlay.dll)에서 로스트템플 8시→12시 드라군 24기: 두 모드 모두 24/24 도착, Flow가 더 빠름
- Release + `OPENBW_ENABLE_UI=1`: `PathOverlay.dll`, `libOpenBWData.dll`(SDL2), `BWAPILauncher.exe`, `flowbench.exe`
- 선택 0x09, 우클릭 0x14, A/S/M/H/P, 그룹 0x13, 생산 0x1F, 경로 오버레이(범례·키 O)
- HUD: 미네랄/가스/인구, 빈 3×3 카드, 미니맵

손으로 아직 안 확인 (창을 잡고 눈으로):

1. `.\run-lost-temple.cmd --compare --auto` — 창 두 개가 뜨고 제목이 모드 이름인가, 양쪽이 같이 출발하는가
2. `--compare`에서 한쪽 창의 클릭·키가 다른 창에도 들어가는가
3. Flow 창에서 유닛을 선택하면 흰 격자 테두리와 `FLOW`가 보이는가, 걷는 모습이 떨리지 않는가
4. 게이트웨이 D 드라군, Ctrl+1 그룹

Flow에 아직 없는 것 (설계 문서 "넣지 않은 것", "남은 문제"):

- 이미 멈춘 유닛이나 명령과 무관한 유닛을 비켜 서게 하는 일. 지금은 돌아간다 (가까이는 주변 창 안에서, 멀리는 그 유닛들을 뺀 비용장을 맵 전체에 다시 계산해서)
- 그래서 서 있는 유닛이 하나뿐인 통로를 다 막으면 지나가지 못한다. 그 앞에서 기다리다가 열리면 간다 (`flowbench --scen plug,vs_plug`로 확인)
- 일꾼, 유닛을 쫓는 이동
- 격자와 비용장을 파일에 저장하는 일. 게임 상태를 복사하면 그대로 이어지지만, 그것들을 담지 않은 파일에서 불러온 게임은 다시 계산하고 끊기지 않은 게임과 다르게 흘러간다

아직 없음 (play-ui.md 대비):

- 마법 타겟은 대부분 Move로 나감 (Rally 제외). 리서치/업글/모프/라바 선택 패킷 없음
- 캐리어/리버는 표가 Train이라 0x1F (0x27 아님)
- Idle Esc 건설/생산 취소, F2–F4, Space, Tab, 초상 그리드, 큐 클릭 취소
- Addon/Land/Load/Unload/Gather/Repair 실주문

Windows 런처는 `BWAPILauncher.exe`(PE). 폴더의 `BWAPILauncher`는 Linux ELF. MPQ는 커밋하지 않는다.
