# bw-pathing

OpenBW + BWAPI 위에서 **브루드워 지상 유닛의 경로추종 두 가지**를 나란히 비교하는 작업 저장소입니다.

- **Original** — 원작 그대로. 점 목록을 따라 걷다가 부딪히면 기다리거나 옆걸음하거나 길을 다시 찾는다.
- **Flow** — 명령마다 맵 전체의 "목적지까지 남은 비용"을 한 번 계산해 부대가 공유하고, 유닛은 자기 자리에서 내리막으로 걸으며 닿기 전에 서로 비킨다. 원작 엔진이 쓸 수 없던 전처리를 쓴다.

유닛 크기·속도·회전 속도·지형 충돌·겹치지 않는 규칙은 두 모드에서 똑같이 엔진 것이다.

블리자드 에셋(MPQ, 공식 맵)은 git에 없습니다. 실행 파일은 이 루트의 `bwapi-run\` 에 둡니다.

## 레이아웃

```
bw-pathing/          이 폴더가 유일한 프로젝트 루트
  openbw/            OpenBW 엔진 포크 (서브모듈, branch flow-follow)
  bwapi/             BWAPI-for-OpenBW 포크 (서브모듈, branch flow-follow)
  overlay/           Flow 모드(flow/), 비교 벤치(bench/), 플레이 UI 모듈, 설명 페이지(explain/), 영상(video/)
  docs/              계획·알고리즘 설명
  bwapi-run/         실행 전용 (MPQ, 맵, ini). gitignore
  _upstream/         예전 업스트림 클론. 빌드에 안 씀. gitignore
```

## 영상

- [하지만 IQ300 드라군이 출동한다면 어떨까?](https://youtu.be/eIP8IPh1hD4) (2026-12-24, 태그 `video-1-dragoon`). 만드는 법은 [overlay/video/README.md](overlay/video/README.md)

## 문서

- [docs/PLAN.md](docs/PLAN.md) — 목표, 구조, 다음 작업 (이어하기용)
- [docs/superpowers/specs/2026-12-20-flow-follow-design.md](docs/superpowers/specs/2026-12-20-flow-follow-design.md) — Flow 모드의 설계와 측정 결과
- [docs/play-ui.md](docs/play-ui.md) — 인게임 마우스·단축키·패킷 맵핑 (구현 전 검토용)
- [docs/path-follow-explained.html](docs/path-follow-explained.html) — 이동 상태·조건·시계 (브라우저로 열 것)

## 클론

```
git clone --recurse-submodules https://github.com/yurokji/bw-pathing.git
```

이미 클론했다면:

```
git submodule update --init --recursive
```

## 빌드 (개요)

작업 디렉터리에서:

```
cmake -S bwapi -B bwapi/build -DCMAKE_BUILD_TYPE=Release -DOPENBW_DIR=openbw -DOPENBW_ENABLE_UI=1 -G Ninja -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build bwapi/build --config Release
```

실행은 루트의 `bwapi-run` (MPQ 세 개 + maps + bwapi-data). Windows에서 로스트템플 휴먼 플레이:

```
.\run-lost-temple.cmd
```

빌드된 `BWAPILauncher.exe`와 PathOverlay.dll을 런타임 폴더에 복사한 뒤 창을 연다. 자세한 내용은 PLAN.md.

두 모드를 창 두 개로 나란히 보기 (왼쪽 Original, 오른쪽 Flow, 같은 드라군 24기):

```
.\run-lost-temple.cmd --compare
.\run-lost-temple.cmd --compare --auto
```

창 없이 수치로 비교 (맵·시나리오·시드별 도착 수, 도착 시간, 서 있던 비율, 프레임당 계산 시간):

```
bwapi\build\bin\flowbench.exe bwapi-run bwapi-run\maps --maps all --seeds 2
```

비공식 연구 프로젝트입니다. StarCraft / Brood War는 Blizzard Entertainment의 상표입니다.
