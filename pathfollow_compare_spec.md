# Brood War 경로추종 비교 실험 — 구현 명세

버전: 1.0  
목적: 하니스에서 전처리 ON/OFF × 추종기 2종을 교차 비교한다.  
이 문서에 없는 알고리즘·표현(Navmesh, WHCA*, Continuum, 유량 분할)은 구현하지 않는다.

---

## 0. 한 줄

기존 8×8 워크타일과 엔진 이동/충돌은 유지한 채, **고수준 그래프에만 폭 주석을 달 수 있게 하고**, 로컬 추종을 **원본 상태기계** 또는 **ORCA** 중 하나로 갈아 끼운다.

---

## 1. 하지 말 것

- Navmesh, CDT, visibility graph 도입
- WHCA*, CA*, CBS, PIBT, Continuum Crowds, 순수 Flow Field
- 초크 용량으로 부대를 여러 길에 나누는 유량 플래너
- 수확 유닛 충돌 무시 핵을 전 유닛에 확장
- 엔진 워크타일 해상도 변경, 유닛 히트박스 변경
- “더 빠른 A*” (JPS, HPA* 클러스터 재분할)만 넣는 최적화
- 원본 경로 코드를 리버스해 재작성. 원본은 엔진/하니스 기존 추종을 **호출**만 한다

---

## 2. 좌표계와 틱

| 이름 | 정의 |
|---|---|
| pixel | 엔진 위치. 정수. |
| walk tile | 8×8 pixel. walkable bit은 이 격자. |
| region | 맵 로드 시 엔진이 만든 SAI region. 새로 분할하지 않는다. |
| frame | 하니스 논리 프레임 1회. 모든 추종기는 이 틱에 1회 `step()` |

유닛 발자국:

- `half_w_px`, `half_h_px`: 엔진 충돌 박스의 반폭/반높이 (스프라이트 아님)
- `r_px = max(half_w_px, half_h_px)` — ORCA 원 근사
- `r_tiles = ceil(r_px / 8)`

동일 시나리오의 모든 셀에서 이 숫자는 같아야 한다.

---

## 3. 공통 아키텍처

두 층만 둔다.

```
Order(rally_point)
  → SlotAssigner.assign(units, rally_point)     # 도착 슬롯. 전처리와 무관하게 항상 동작
  → HighLevelPlanner.path(unit, slot)           # PREPROCESS off/on
  → LocalFollower.step(unit, path, world)       # original | orca
  → Engine.apply_motion(unit, command)
```

인터페이스는 이 네 개로 고정한다. 이름만 같으면 구현 언어는 무관하다.

### 3.1 SlotAssigner

입력: 유닛 목록, 집결 픽셀 `G`, 유닛별 `r_px`  
출력: 유닛 → 슬롯 픽셀. 명령 시점에 한 번만. 도중에 재할당하지 않음.

슬롯 규칙:

1. `G`가 속한 walk tile을 중심으로, walkable이고 정적 장애물과 `r_tiles`만큼 떨어진 타일만 후보.
2. 후보를 `G`에 가까운 순으로 정렬.
3. 같은 크기 유닛끼리 슬롯 중심 간 거리가 `2 * r_px + 2` pixel 이상.
4. 후보가 유닛 수보다 적으면, 같은 제약으로 반경을 8 pixel씩 늘려 재생성. 무한 루프 금지. 상한 반경 32 tiles.
5. 할당은 헝가리안 또는 greedy 최근접. 구현은 하나를 고르고 로그에 이름을 남긴다.

금지: 모든 유닛의 목표를 동일 픽셀 `G`로 두는 것.

### 3.2 HighLevelPlanner

입력: 유닛, 슬롯, `PREPROCESS`  
출력: 웨이포인트 목록 (pixel). 비면 “경로 없음”.

웨이포인트는 region 포탈 중심 또는 corridor 간선 샘플이다. 8×8 전체 A* 격자 경로를 웨이포인트로 쏟지 않는다. 로컬 추종기가 포탈 사이를 잇는다.

### 3.3 LocalFollower

입력: 유닛 상태, 현재 경로, 월드(정적 walkable + 다른 유닛 위치/속도)  
출력: `MotionCommand`

```
MotionCommand:
  kind: MOVE_TO | SET_VELOCITY | STOP
  x, y          # MOVE_TO일 때 pixel
  vx, vy        # SET_VELOCITY일 때 pixel/frame
```

엔진이 속도 직접 주입을 못 하면 `SET_VELOCITY`는 “현재 위치 + normalize(v)*step_px”로의 `MOVE_TO`로 강등한다. 강등 여부는 로그에 남긴다. 한 실험 배치 안에서 강등 규칙은 불변.

### 3.4 Engine.apply_motion

하니스가 이미 쓰는 이동 적용 경로 하나만 사용. 추종기마다 다른 텔레포트/충돌 무시 채널을 만들지 않는다.

---

## 4. 전처리 OFF / ON

전처리는 **고수준 그래프 주석**이다. walkable 비트맵을 다시 그리지 않는다.

### 4.1 공통으로 미리 계산 (ON/OFF 둘 다 존재)

맵 로드 1회.

1. `clearance[tx,ty]`: 해당 walk tile에서 가장 가까운 unwalkable까지의 거리. 거리 척도는 **체비쇼프**(8방향, 타일 단위). unwalkable은 0.
2. 엔진 region과 region 인접(포탈). 포탈은 두 region이 맞닿는 walk tile 집합.

포탈 레코드:

```
Portal:
  a, b          # region id
  tiles[]       # 맞닿는 walk tiles
  width_tiles   # min(clearance[t] for t in tiles)
  center_px     # tiles의 픽셀 중심
```

`width_tiles`는 OFF일 때도 계산해 두고, OFF 플래너는 읽지 않는다. 메트릭 `width_violation`이 OFF에서도 측정되어야 하기 때문이다.

### 4.2 PREPROCESS = off

고수준 그래프: 엔진 region 그래프 그대로.

- 간선 비용: 포탈 중심 사이 유클리드 pixel (또는 엔진이 주는 region 거리. 하나를 고정)
- **폭 필터 없음**. 모든 유닛이 같은 간선 집합을 쓴다
- 시작 region → 슬롯 region 최단경로. 웨이포인트 = 경로상 포탈 `center_px` + 최종 슬롯

로컬 원본 추종기는 이 웨이포인트를 “이동 목표 체인”으로만 받는다. 엔진 원본이 자체적으로 전역 경로를 다시 짜면, 하니스는 **짧은 다음 웨이포인트만** 넘겨 원본의 전역을 무력화한다. 이 제약을 어기면 OFF/ON 비교가 무효다.

### 4.3 PREPROCESS = on

같은 그래프에 필터만 추가한다.

유닛 `u`가 간선(포탈) `e`를 쓸 수 있는 조건:

```
e.width_tiles >= r_tiles(u) + 1
```

`+1`은 타일 양자화 여유. 매직 넘버를 바꾸면 모든 셀을 다시 돌려야 하므로 기본값 고정.

- 쓸 수 없는 간선은 그 유닛의 그래프에서 삭제
- 남은 그래프에서 최단경로
- 경로 없음이면 해당 유닛 `UNREACHABLE`. 슬롯을 옮기지 않는다. 메트릭에 기록하고 그 유닛은 시나리오 실패로 남긴다 (다른 유닛은 계속)

ON이라고 간선을 새로 만들거나 region을 다시 자르지 않는다.

### 4.4 폭 위반 카운터

매 프레임, 유닛의 발자국이 덮는 walk tile 중 `clearance < r_tiles` 이면 `width_violation_frames += 1`.  
ON에서 이 값이 OFF보다 의미 있게 줄지 않으면 전처리가 고수준 경로에 실제로 연결되지 않은 것이다.

---

## 5. 추종기

### 5.1 original

엔진/하니스의 기존 경로추종 + 충돌 상태기계를 그대로 쓴다.

매 프레임:

1. 경로의 현재 웨이포인트 `W`를 목표로 원본 이동 명령
2. `|pos - W| < arrive_px` 이면 다음 웨이포인트. `arrive_px = max(16, r_px)`
3. 원본이 멈춘 것처럼 보여도 재명령 주기는 **최소 8프레임**. 매 프레임 스팸 클릭 금지 (원본 성능을 왜곡함)

원본 상태기계 내부는 재구현하지 않는다. 관측만 한다.

### 5.2 orca

논문: van den Berg et al., Reciprocal n-body Collision Avoidance (ORCA).

유닛 `i` 상태:

```
p    pixel (float로 계산, 적용 시 엔진이 허용하는 정밀도로)
v    pixel/frame
v_pref
r_px
v_max    엔진 이동속도 (pixel/frame). 유닛 타입에서 읽음
```

매 프레임:

1. `v_pref`: 현재 웨이포인트 방향, 길이 `min(v_max, dist/1)`. 웨이포인트 도달 판정은 original과 동일 `arrive_px`
2. 이웃: `|p_j - p_i| <= neighbor_r` 인 아군만. `neighbor_r = 4 * r_px + 32`. 적 유닛은 이 실험에서 정적 장애물도 에이전트도 아님 (시나리오에 적을 두지 않음)
3. 정적 장애물: 이웃 반경 안의 unwalkable walk tile을 **정지한 원**으로 넣는다. 타일 중심, 반지름 4 pixel. 타일 전부 넣지 말고, 유닛이 향하는 쪽 전방 180°만
4. `tau = 8` 프레임. `dt = 1` 프레임
5. ORCA로 `v_new` 계산, `|v_new| <= v_max`
6. `MotionCommand(SET_VELOCITY, v_new)`  
   강등 시: `MOVE_TO(p + v_new * look_ahead)`, `look_ahead = 4` 프레임

ORCA가 해를 못 내면 `v_new = 0.5 * v_pref`가 아니라 **0**으로 두고 `orca_fail_frames += 1`. 침묵한 채 다른 휴리스틱으로 메우지 않는다.

구현 허용: RVO2 라이브러리의 ORCA. 자체 구현도 가능. 라이브러리를 쓰면 버전을 로그에 적는다.

금지:

- 밀도장, flow field를 ORCA 앞에 얹기
- 전처리 ON일 때 ORCA가 그래프를 다시 탐색하기. `v_pref`는 웨이포인트만 본다

---

## 6. 실험 행렬

정확히 4셀. 이름 고정.

| cell_id | PREPROCESS | FOLLOWER |
|---|---|---|
| A | off | original |
| B | on  | original |
| C | off | orca |
| D | on  | orca |

한 시나리오 × 4셀 × `repeats=5`.  
repeat 간 차이는 초기 위치 지터뿐이다. 지터: 각 유닛에 ±4 pixel, walkable 안으로 클램프. 시드 `scenario_id * 100 + repeat`.

---

## 7. 시나리오

맵은 하니스가 이미 로드할 수 있는 Brood War 맵. 새 지형 엔진 금지.

공통:

- 아군만. 적·공격·스킬 없음
- 시작 시 정지, 1프레임에 전원 집결 명령
- 제한 시간 `T_max = 24 * 60 * 2` 프레임 (논리 24fps 가정 시 2분). 엔진 fps가 다르면 **초 단위 120초**로 환산해 고정
- 집결 성공: 유닛이 자기 슬롯의 `arrive_px` 안 **그리고** 속도 `< 0.25 px/frame` 을 8프레임 연속

반드시 3개:

**S1 OpenRally**  
넓은 평지. 시작 군집과 `G` 사이에 초크 없음.  
유닛: 동일 타입 12기 (질럿 또는 마린 중 맵에 맞는 것. 타입을 로그).  
목적: 전처리 효과가 거의 0이어야 한다. S1에서 ON이 크게 이긴다면 구현 버그.

**S2 SingleChokeSame**  
시작과 `G` 사이 초크 하나. 그 초크 `width_tiles`가 실험 유닛 `r_tiles+1` 이상.  
유닛: 동일 타입 12기.  
목적: 적체의 기본 장면.

**S3 SingleChokeMixed**  
S2와 같은 지형.  
유닛: 소형 8 + 대형 4. 대형 `r_tiles`가 초크 `width_tiles`보다 작아야 통과 가능.  
목적: ON이 대형에게 다른 간선을 주는지, 못 주면 `UNREACHABLE`인지가 드러난다.

권장 4번째 (시간 되면):

**S4 TwoChoke**  
평행 초크 2개, 한쪽이 더 짧고 더 좁음.  
유닛: 소형 16.  
목적: 이 명세의 전처리는 유량을 나누지 않으므로, 짧은 초크가 폭만 충분하면 전원 그쪽으로 간다. “안 나누는 것”이 버그가 아님을 확인하는 음성 대조.

시나리오 정의 파일에 시작 좌표, `G`, 초크 측정선(아래 8.2)을 숫자로 박는다. 스크린샷만으로 정의하지 않는다.

---

## 8. 메트릭

프레임 0 = 집결 명령 프레임.

### 8.1 유닛

- `arrival_frame[u]`: 성공 판정 첫 프레임. 실패면 `T_max + 1`
- `makespan`: 성공한 유닛의 max arrival. 한 명이라도 `UNREACHABLE`이거나 `T_max` 초과면 시나리오 실패 플래그 + makespan = `T_max + 1`
- `mean_arrival`: 성공 유닛만
- `success_count`

### 8.2 초크 통과량

시나리오에 초크 폴리라인 1개 (S4는 2개). walk tile 중심을 잇는 선분.

- 유닛 중심이 선분의 시작측에서 끝측으로 건너면 1회
- `throughput[t]`: 프레임 t에 건넌 수
- `throughput_peak`, `throughput_mean` (첫 통과 ~ 마지막 통과 구간)

S1은 초크 없음. 이 메트릭 생략.

### 8.3 정지

`speed_px = |p_t - p_{t-1}|`  
`stopped` iff `speed_px < 0.25` 그리고 아직 미도착.

- `stop_frame_ratio` = 전 유닛 미도착 프레임 중 stopped 비율

### 8.4 전처리가 쓰였는가

- `width_violation_frames` (4.4)
- `unreachable_count`
- `highlevel_edge_count`: 유닛이 실제로 따른 고수준 간선 수 (평균)

### 8.5 ORCA

- `orca_fail_frames`
- `mean_speed_when_moving`

### 8.6 비용

- `planner_ms` 고수준 경로 1회 (명령 시점)
- `follower_ms_avg` 프레임당 로컬 추종
- `follower_ms_max`

### 8.7 출력

셀마다 JSON 1개 + 전 셀 요약 CSV 1개.

JSON 필수 키:

```
scenario, cell_id, preprocess, follower, repeat, seed,
unit_types, n_units,
makespan, mean_arrival, success_count, unreachable_count,
stop_frame_ratio, width_violation_frames,
throughput_peak, throughput_mean,
planner_ms, follower_ms_avg, follower_ms_max,
orca_fail_frames,
arrived: [{unit_id, arrival_frame}]
```

---

## 9. 구현 순서 (에이전트)

한 단계가 아래 완료 조건을 통과하기 전에 다음 단계로 가지 않는다.

1. **슬롯 + 로깅 + S1을 original / PREPROCESS off로만**  
   완료: 12기가 T_max 안에 각자 다른 슬롯에 도착. 두 유닛이 같은 슬롯이면 실패.
2. **clearance + portal width 계산, 디버그 덤프**  
   완료: 맵 이미지 또는 텍스트 그리드에 clearance와 초크 width가 육안으로 맞음. S2 초크 width가 평지보다 작음.
3. **HighLevelPlanner OFF/ON**  
   완료: 같은 시작·목표에서 ON의 간선 집합 ⊆ OFF (폭 필터만 제거이므로). S1에서 ON과 OFF의 웨이포인트가 사실상 동일.
4. **original이 웨이포인트 체인만 따르게 연결**  
   완료: S2 cell A가 기존 하니스 원본과 비슷하게 초크에서 적체. 매프레임 재명령 없음.
5. **ORCA**  
   완료: S1 cell C가 A보다 `stop_frame_ratio`가 낮거나 비슷하면서 도착. 벽을 뚫지 않음.
6. **S2, S3 4셀 × 5 repeat 배치**  
   완료: 8.7 파일 생성. S1에서 cell B의 makespan이 A 대비 ±15% 밖이면 전처리 구현을 의심하고 멈춤.

---

## 10. 결과 해석 (구현 완료 판정이 아님)

기대. 어긋나면 먼저 버그를 의심한다.

| 관측 | 의미 |
|---|---|
| S1에서 A≈B≈C≈D | 정상. 전처리가 할 일이 없는 맵 |
| S2에서 B가 A보다 width_violation만 줄고 makespan은 비슷 | 전처리가 경로만 바꾸고 적체는 로컬 문제 |
| S2에서 C가 A보다 stop_frame_ratio↓, makespan↓ | 정지가 병목이었다 |
| S2에서 D가 C보다 추가로 이김 | 폭을 아는 경로 + 밀기의 상호작용 |
| S3에서 ON만 대형이 다른 포탈을 씀 | 전처리가 타입에 연결됨 |
| S4에서 전원 짧은 초크 | 정상. 이 명세는 유량을 안 나눔 |

---

## 11. 하니스 연동 메모

- OpenBW/BWAPI 유닛 위치·속도·이동 명령을 기존 하니스 경로로만 읽고 쓴다
- 커스텀 추종기가 엔진 충돌을 끄지 않는다. ORCA가 밀어낸 속도가 엔진 충돌과 싸우면, 그 싸움도 결과의 일부다. 충돌을 끄면 C/D가 가짜로 이긴다
- 드라군처럼 발자국이 큰 유닛은 `r_px`를 박스 반폭으로 둘 것. 원 근사가 박스보다 작으면 벽을 스친다

---

## 12. 완료 정의

다음이 모두 있으면 구현 완료.

- 셀 A–D를 S1–S3에서 repeat 5로 돌린 JSON+CSV
- S1 교차셀 makespan이 서로 15% 안
- 전처리 ON 그래프가 OFF의 폭 필터라는 단언을 코드에서 한 함수로 확인할 수 있음 (`usable(u,e)` 한 곳)
- 원본 추종 재구현 없음
- Navmesh/WHCA*/ Continuum/유량분할 코드 없음
