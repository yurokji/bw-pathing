# bw-pathing

OpenBW + BWAPI 위에 **브루드워 지상 길찾기(드라군 군집·언덕 꼬임)** 를 시각화하는 작업 저장소입니다.

블리자드 에셋(MPQ, 공식 맵)은 git에 없습니다. 실행 파일은 이 루트의 `bwapi-run\` 에 둡니다.

## 레이아웃

```
bw-pathing/          이 폴더가 유일한 프로젝트 루트
  openbw/            OpenBW 엔진 포크 (서브모듈, branch master)
  bwapi/             BWAPI-for-OpenBW 포크 (서브모듈, branch develop-openbw)
  overlay/           경로 오버레이
  docs/              계획·알고리즘 설명
  bwapi-run/         실행 전용 (MPQ, 맵, ini). gitignore
  _upstream/         예전 업스트림 클론. 빌드에 안 씀. gitignore
```

## 문서

- [docs/PLAN.md](docs/PLAN.md) — 목표, 구조, 다음 작업 (이어하기용)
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
cmake -S bwapi -B bwapi/build -DCMAKE_BUILD_TYPE=Release -DOPENBW_DIR=../openbw -DOPENBW_ENABLE_UI=1
cmake --build bwapi/build --config Release
```

실행은 루트의 `bwapi-run` (MPQ 세 개 + maps + bwapi-data). Windows에서 로스트템플 휴먼 플레이:

```
.\run-lost-temple.cmd
```

빌드된 `BWAPILauncher.exe`와 PathOverlay.dll을 런타임 폴더에 복사한 뒤 창을 연다. 자세한 내용은 PLAN.md.

비공식 연구 프로젝트입니다. StarCraft / Brood War는 Blizzard Entertainment의 상표입니다.
