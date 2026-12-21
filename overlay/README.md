# overlay

| 폴더·파일 | 내용 |
|---|---|
| `flow/` | **Flow 추종 모드.** 격자·비용장·조향·국소 계획(엔진 없이 테스트되는 헤더)과 엔진 연결부 `flow_engine.inl` |
| `bench/flowbench.cpp` | 창 없이 두 모드를 같은 명령으로 돌려 표로 비교 |
| `follow/follow_mode.h` | 모드 두 개의 이름·색·순환 |
| `PathOverlay.*` | BWAPILauncher용 얇은 AI 모듈: 시나리오 유닛 생성, 도착 테스트 |
| `play_*` | 휴먼 플레이 UI의 커맨드 카드·글꼴·시나리오 배치 |
| `tests/` | `PathOverlayTests` |

Flow 모드의 설계와 측정 결과는 `docs/superpowers/specs/2026-12-20-flow-follow-design.md`.

## PathOverlay

BWAPILauncher용 얇은 AI 모듈. `onStart`에서 `enableFlag(UserInput)`만 켠다. 실제 선택·우클릭·A/S/M/H/P는 OpenBW UI 스레드가 패킷을 만들어 `QueueCommand`/`input_action`으로 넣는다.

빌드된 DLL을 루트 런타임으로 복사한다 (MPQ 커밋 금지):

```
bwapi-run\bwapi-data\AI\PathOverlay.dll
```

ini 예: `bwapi-overlay.ini.example`.

## 테스트

```
cmake --build bwapi/build
bwapi/build/bin/PathOverlayTests.exe
```

`overlay`만 따로 빌드해도 된다 (`cmake -S overlay -B overlay/build -G Ninja`). Flow 모드의 격자·비용장·조향·국소 계획 테스트는 `tests/test_flow.cpp`에 있고 엔진 없이 돈다.

## 두 모드 비교

**화면으로** — 창 두 개, 왼쪽 Original, 오른쪽 Flow. 같은 시나리오(`8to12`: 드라군 24기), 부대 1·2번이 미리 지정돼 있다. 포커스가 있는 창에서 한 클릭·키 입력이 다른 창에도 똑같이 들어간다.

```
.\run-lost-temple.cmd --compare           직접 명령
.\run-lost-temple.cmd --compare --auto    12시 스타트로 자동 이동, 끝나면 화면에 결과
.\run-lost-temple.cmd --scenario 8to12 --mode 1    창 하나, Flow로 고정
```

**수치로** — `flowbench`. BWAPI도 창도 없이 엔진만 돌린다. MPQ와 맵은 `bwapi-run`의 것을 읽는다.

```
bwapi\build\bin\flowbench.exe bwapi-run bwapi-run\maps --maps all --seeds 2 --csv out.csv
bwapi\build\bin\flowbench.exe bwapi-run bwapi-run\maps --maps "(4)Lost Temple.scm" --scen cross,retarget
```

| 시나리오 | 내용 |
|---|---|
| `one12` `two24` `four48` `eight96` | 드라군 1·2·4·8부대가 한 스타트에서 다른 스타트로 |
| `cross` | 두 부대가 서로의 자리로 (정면 교행) |
| `split` | 두 부대가 서로 다른 곳으로 |
| `retarget` | 이동 중에 목적지를 여러 번 바꿈 |
| `mixed` | 질럿·드라군·마린·울트라리스크 혼성 |
| `bystand` | 길 위에 명령과 무관한 유닛이 서 있음 |
| `build` | 출발한 뒤 길 위에 건물이 올라옴 |

한 줄은 맵·시나리오·시드 하나를 두 모드로 돌린 결과다. `arr` 도착 수, `last` 마지막 유닛 도착 프레임, `mean` 평균 도착 프레임, `stop` 도착 전 서 있던 프레임의 비율, `msmax` 가장 느린 프레임(ms). 끝에 시나리오별 요약표가 나온다. 도착하지 못한 유닛은 한도(6000프레임)에 도착한 것으로 센다.

출발 자리와 목적지는 스타트 위치와 맵 중앙에서 가장 가까운, 한 변 160px 정사각형이 들어가는 열린 자리로 고른다. 좁은 자리를 찍으면 원작의 부대 이동 명령이 목적지를 부대 중심 기준으로 바꿔서, 같은 클릭인데 두 모드가 서로 다른 곳으로 간다. `FLOWBENCH_TARGETS=1`을 주면 맵마다 고른 자리를 stderr에 적는다.

`FLOWBENCH_RULES=1`을 주면 두 모드 모두에서 매 프레임 규칙 위반을 센다: 유닛끼리 겹친 것, 설 수 없는 지형에 선 것, 명령받지 않았는데 움직인 유닛, 그리고 한 프레임 걸음 길이(유닛 종류별로 Original의 최대보다 긴 Flow의 걸음 수). 끝에 표로 나온다.

`--scen plug`는 비교표에 들어가지 않는 시나리오다. 길의 가장 좁은 곳을 서 있는 질럿으로 완전히 막았다가 나중에 연다. 막힌 동안 지나간 유닛·이동을 그만둔 유닛·밀려난 질럿·프레임 시간과, 열린 뒤 도착한 유닛을 stderr에 한 줄로 적는다.

`bystand`와 `build`는 길을 막는 배치를 만들지 않는다. 놓은 뒤에도 드라군보다 사방 4px 큰 상자가 픽셀 단위로 이어서 지나갈 수 있어야 그 자리에 놓는다.

런처 경로(BWAPI 포함)로 한 번 확인하려면 `BW_PATHING_SCENARIO=8to12`, `BW_PATHING_REACH_TEST=1`, `BW_PATHING_FOLLOW_MODE=0|1`을 주고 `BWAPILauncher.exe`를 실행한다. 결과는 `follow_reach_last.txt`(또는 `BW_PATHING_REACH_OUT`)에 적힌다.

경로 점 목록·말풍선·이전/새 경로 비교는 OpenBW UI가 선택 유닛에 그린다 (`play_draw_path_overlay`). 규격은 `docs/play-ui.md` §15. 색·심볼 약속은 그 표와 `docs/PLAN.md` 시각화 절.

인게임에서 보는 법:

저장소 루트에서 `.\run-lost-temple.cmd` (더블클릭 가능). DLL·ini·환경변수는 스크립트가 넣는다.

시나리오 (빌드오더 생략):

```
.\run-lost-temple.cmd --scenario 8to12
```

8시에 가까운 스타트(로스트템플 4스타트면 서쪽)에 넥서스·프로브 + 파일런 8·게이트 3·드라군 24. 상대 없음. 이동은 직접 우클릭. F9 = 미네랄/가스/서플라이 무제한 토글 (기본 꺼짐).

수동이면:

1. `PathOverlay.dll`을 `bwapi-run\bwapi-data\AI`에 두고 `ai = bwapi-data/AI/PathOverlay.dll` (예: `bwapi-overlay.ini.example`).
2. BWAPILauncher를 `bwapi-run` cwd로 실행. 로스트템플, 프로토스.
3. 드라군을 선택하고 우클릭으로 걷게 한다. 선택 유닛에 충돌 상자, 목적지 점선+X, `short_path` 구간 선, 다음 점 큰 원+화살, S/E, 먼 리전 다이아몬드, 막힘 숫자가 뜬다.
4. 주 선택(마지막 좌클릭, 없으면 선택 첫 유닛)이 **걸어가는 유닛**이면 머리 위에 한글 말풍선. 나머지 선택은 심볼만.
   범례·말풍선·HUD 글자는 Windows 폰트 `나눔고딕` (없으면 Noto Sans KR / 맑은 고딕). 5x7 비트맵은 한글이 없어서 `¾H°È`처럼 깨져 보였다.
5. 우하단 3×3 커맨드 카드는 **클릭 가능**. 노란 단축키 + 흰 이름. 아직 안 열린 생산/업글/마법은 회색. 빈 땅 좌클릭은 선택을 지워서 경로/말풍선을 끈다.
   A/M/P/랠리 대상 지정 중에는 마우스에 조준 테두리가 따라가고, 클릭한 지점에 원작처럼 줄어드는 박스 애니메이션이 뜬다. 선택 건물은 랠리 깃발.
   화면 스크롤은 게임 화면 **안쪽** 가장자리만. 창 밖으로 마우스가 나가면 스크롤하지 않는다. 최대화해도 논리 해상도는 800×600을 키워서 그린다.

**F8** (또는 Pause / `) : 프레임 디버거. 상단에 `<<` `<` `>` `>>` `LIVE`와 절대 **FRAME** 번호. `[`/`,` 이전, `]`/`.` 다음 (Shift=8프레임). `LIVE` 또는 F8로 실시간 복귀.

**F7** : 화면 안 **전체 타일 리전** 윤곽 토글. 이웃 리전은 색이 다름. 선택 유닛의 청록 점 목록은 그대로.

**F6** : 추종 모드 두 개를 순환. HUD `F6 FOLLOW 0 orig` / `1 flow`. 선택 중이면 그 그룹에 적용. `--mode`나 `--compare`로 연 창은 모드가 고정돼 F6이 듣지 않는다.

| Id | HUD | 내용 |
|---|---|---|
| 0 | orig | 원작 FollowPath. 막히면 최대 25프레임 대기 후 옆걸음/재탐색. **기본값** |
| 1 | flow | 공유 비용장을 따라 걷고, 닿기 전에 방향을 바꿔 비킨다. 지상 전투 유닛이 지점으로 이동할 때 적용 (일꾼, 유닛을 쫓는 이동은 원작 그대로) |

Flow 유닛을 선택하면 그 유닛 크기가 설 수 있는 바닥의 테두리가 흰 선으로 그려지고 왼쪽 위에 `FLOW`가 뜬다. Flow 유닛의 경로는 점 하나(지금 향하는 조준점)뿐이라 리전 다이아몬드는 그리지 않는다.

6. 건물·알을 클릭하면 생산 큐/연구/업글/건설 % 말풍선. 경로 선은 안 그린다.
5. 키 **O**: 이전 경로 회색 점선 비교와 미니맵 옆 범례를 같이 켠다/끈다. 기본 ON.

팔레트: Follow 초록, Wait 보라, Slide 청록, Repath 주황, Stop 빨강, FixCollision 노랑.
