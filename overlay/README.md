# overlay

커맨드 카드 표(`play_commands.*`)와 휴먼 플레이 모듈(`PathOverlay`)을 둔다.

## PathOverlay

BWAPILauncher용 얇은 AI 모듈. `onStart`에서 `enableFlag(UserInput)`만 켠다. 실제 선택·우클릭·A/S/M/H/P는 OpenBW UI 스레드가 패킷을 만들어 `QueueCommand`/`input_action`으로 넣는다.

빌드된 DLL을 루트 런타임으로 복사한다 (MPQ 커밋 금지):

```
bwapi-run\bwapi-data\AI\PathOverlay.dll
```

ini 예: `bwapi-overlay.ini.example`.

## 테스트

정확성(`PathOverlayTests`)과 성능(`FollowPerfTests`)은 **별도 바이너리**. PathOverlayTests는 루프를 재지 않는다. `test_follow_perf.cpp`는 PathOverlayTests에 링크하지 않는다.

```
cmake -S overlay -B overlay/build -G Ninja
cmake --build overlay/build
overlay/build/PathOverlayTests.exe
```

성능만 따로 (기본 테스트 실행에 포함하지 않음). env `FOLLOW_PERF=1` 이거나 이 타깃:

```
overlay/build/FollowPerfTests.exe
```

출력은 `mode, agents, ns/step`.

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

**F6** : 추종 모드 두 개만 순환. HUD `F6 FOLLOW 0 orig` / `1 go`. 선택 중이면 그 그룹에 적용.

| Id | HUD | 실제 차이 |
|---|---|---|
| 0 | orig | 원작 FollowPath. 막히면 최대 25프레임 대기 후 옆걸음/재탐색. **기본값** |
| 1 | go | **같은 길.** 막히면 3프레임만 대기하고 옆걸음(Slide)을 먼저 시도. |

Straight·캐럿·RVO 라벨은 뺌. 길을 바꾸면 통로에서 멈추고, 이름만 다른 원작은 변별력이 없음.

언덕에서 모드를 나눠 보려면 위의 `--scenario 8to12` 를 쓴다. 알고리즘 유닛 테스트 게이트는 아니다.

6. 건물·알을 클릭하면 생산 큐/연구/업글/건설 % 말풍선. 경로 선은 안 그린다.
5. 키 **O**: 이전 경로 회색 점선 비교와 미니맵 옆 범례를 같이 켠다/끈다. 기본 ON.

팔레트: Follow 초록, Wait 보라, Slide 청록, Repath 주황, Stop 빨강, FixCollision 노랑.
