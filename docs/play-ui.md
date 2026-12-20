# 인게임 플레이 UI — 조작 맵핑 (검토용)

구현 전에 이 파일을 본다. **맞는지, 빠진 키가 있는지** 표시해 주면 그때 코드로 간다.

기준: StarCraft: Brood War **1.16.1 영문 기본 단축키**. Grid 레이아웃·리마스터 커스텀 핫키·메인메뉴는 넣지 않는다.

콘텐츠 목적(경로 시각화) 때문에 콘솔 화보는 원작 픽셀 복제가 아니다. **같은 키·같은 마우스 뜻**이 목표다.

---

## 1. 범위

| 넣는다 | 넣지 않는다 |
|--------|-------------|
| 게임 시작 후 플레이 화면 | 메인메뉴, 싱글/멀티 로비, 종족 선택 |
| 선택·이동·공격·채취·건설·생산·업글·마법 | F10 / Alt+M 게임 메뉴 창 |
| 미니맵, 커맨드 카드, 자원, 선택 정보 | Alt+S 저장 / Alt+L 불러오기 / Alt+O 옵션 창 |
| 컨트롤 그룹, 카메라 북마크 F2–F4 | F11 도움말 창 |
| 경로 오버레이 (이 저장소 목적) | 배틀넷 채팅 UI, 동맹 창 |
| Esc로 타겟/건설 취소 | 리마스터 줌(F5/F6), 마우스휠 줌 |

채팅 Enter는 1차에서 무시(키만 삼킴). 나중에 한 줄 입력을 붙일 수 있다.

---

## 2. 지금 엔진이 하는 일 vs 없는 일

OpenBW `ui.h`는 **리플레이 뷰어**다. 선택 원·드래그 박스·미니맵·화면 가장자리 스크롤은 있다. **명령을 게임에 넣지는 않는다.**

| 동작 | 지금 | 목표 |
|------|------|------|
| 좌클릭 / 드래그 선택 | UI `current_selection`만. 게임 `action_st.selection`과 무관 | 선택 패킷(0x09/0x0A/0x0B)도 넣는다 |
| 우클릭 | **화면 드래그(팬)** | 원작: **기본 명령**(이동/공격/채취/랠리). 팬은 가장자리·화살표·미니맵·휠클릭 |
| 키보드 A/S/M/H/P/B… | 일시정지·배속만 (`p`,`a`,`z` 등, 리플레이용) | 원작 명령. 배속은 `+`/`-`만 (싱글) |
| 커맨드 카드 | 없음 | 하단 3×3, 글자 표시, 클릭 가능 |
| 자원 / 인구 | 없음 | 상단 |
| `getMouseState` / `getKeyState` | BWAPI에서 `return false` | UI가 채운다 (봇·오버레이용) |

---

## 3. 구조 (구현 때)

마우스 이벤트는 UI 스레드(`openbw/ui`)만 본다. BWAPI는 클릭을 모른다.

```
[UI 스레드]  마우스/키 → 입력 모드 기계 → 액션 바이트
                 ↓ mutex 큐
[게임 스레드]  input_action / QueueCommand → actions.h
                 ↓
            action_st.selection / 유닛 오더
                 ↓
[UI 스레드]  선택 원, 커맨드 카드, 경로 선 그리기
```

표 데이터(어떤 유닛에 어떤 버튼·키)는 `overlay/`에 순수 테이블로 둔다. 엔진 없이 테스트한다.

명령 패킷은 이미 BWAPI `BW::Orders::*`가 만든다. UI도 그 바이트를 그대로 넣는다. `player_id`는 `input_action` 쪽이 붙인다.

---

## 4. 화면 구역 (히트테스트)

원작 640×480 콘솔을 그대로 쓰지 않는다. OpenBW는 지금 800×600 전체 맵 + 구석 미니맵이다. **맵을 가리지 않는 오버레이 콘솔.**

대략 (창 크기 W×H, 기본 800×600):

| 구역 | 위치 | 입력 |
|------|------|------|
| 맵 | 콘솔을 뺀 나머지 | 선택, 명령, 건설 고스트 |
| 자원 줄 | 상단 오른쪽 | 클릭 없음 |
| 미니맵 | 좌하단 (이미 `get_minimap_area`) | 좌클릭=카메라, 우클릭=그 좌표로 기본 명령 |
| 선택 정보 | 하단 가운데 | 초상·HP/실드·이름·이동 상태 |
| 선택 초상 그리드 | 정보 왼쪽 | 최대 12칸. 클릭=그 유닛만 / Ctrl+클릭=같은 타입만 |
| 커맨드 카드 | 우하단 3×3 | 클릭=해당 명령. 노란 단축키 + 흰 이름 |
| 생산 큐 | 선택 정보 아래 | 클릭=해당 슬롯 취소 (원작 클릭 취소) |

맵 가장자리 ~12px: 카메라 스크롤 (게임 화면 안쪽만. 창 밖은 아님).

---

## 5. 입력 모드

한 번에 하나만.

| 모드 | 들어가는 키/클릭 | 좌클릭 | 우클릭 | Esc |
|------|------------------|--------|--------|-----|
| `Idle` | (기본) | 선택/드래그 | 기본 명령 | 선택 유지 (원작은 빈땅 클릭으로 선택 해제 안 함) |
| `Target` | A/M/P/G/R/마법 등 | 그 명령 발사 | 취소→Idle | 취소→Idle |
| `Place` | B/V 다음 건물 키 | 타일 배치 | 취소→Idle | 취소. 한 번 더면 빌드 메뉴 닫기 |
| `BuildMenu` | B 또는 V | 카드 클릭=건물 고르고 Place | 메뉴 닫기 | 메뉴 닫기 |
| `Chat` | Enter (2차) | — | — | 채팅 닫기 |

Shift를 누른 채 Target/우클릭이면 **큐**(패킷 `queued=1`). 원작 큐 한도는 대략 9.

---

## 6. 마우스

원작 1.16.1 + 이 클라이언트에서만 쓰는 팬.

| ID | 제스처 | 원작 | 우리 | 엔진 |
|----|--------|------|------|------|
| M1 | 맵 좌클릭 유닛 | 그 유닛 선택 (최대 12) | 같음 | `Select` 0x09 |
| M2 | 맵 좌클릭 빈땅 | **선택 유지** (SC2와 다름) | **선택 해제** (경로/말풍선 숨김) | 빈 Select 0x09 |
| M3 | 좌 드래그 박스 | 상자 안 유닛 선택. 아군 우선, 중립만 있으면 중립 | 이미 UI에 있음. **Select 패킷 추가** | 0x09 |
| M4 | Shift+좌클릭 유닛 | 선택에 추가/제거 | 같음 | 0x0A / 0x0B |
| M5 | Ctrl+좌클릭 또는 더블클릭 | 화면 안 같은 타입 전부 | 이미 UI에 있음. 패킷 추가 | 0x09 |
| M6 | Alt+좌클릭 아군 | 그 유닛이 속한 **마지막 선택 묶음** 전부 | 같음 | 0x09 |
| M7 | 선택창에서 Ctrl+좌클릭 초상 | 선택된 것 중 그 타입만 | 같음 | 0x09 |
| M8 | 맵 우클릭 | 기본 명령 (아래 표) | **지금 팬을 이걸로 교체** | `RightClick` 0x14 |
| M9 | Shift+우클릭 | 기본 명령 큐 | 같음 | 0x14 queued |
| M10 | 미니맵 좌클릭 | 카메라 이동 | 이미 있음 | 패킷 없음 |
| M11 | 미니맵 우클릭 | 그 맵 좌표로 기본 명령 | **추가** | 0x14 |
| M12 | 화면 가장자리 | 카메라 | 이미 있음 | 없음 |
| M13 | 화살표 키 | 카메라 | 이미 있음 (스캔코드 79–82) | 없음 |
| M14 | 휠 누른 채 드래그 | 리마스터/일부 클라도 맵 드래그 | **팬은 여기로** (우클릭을 명령에 양보) | 없음 |
| M15 | 커맨드 카드 좌클릭 | 그 버튼 | 추가 | 버튼에 따라 다름 |
| M16 | Place 모드에서 맵 좌클릭 | 건물 배치 | 추가 | `MakeBuilding` 0x0C |
| M17 | Target 모드에서 맵/미니맵 좌클릭 | 지정 명령 | 추가 | `Attack` 0x15 등 |

### 우클릭 기본 명령 (`right_click_action` → `get_default_order`)

엔진 값 (`unit_type_t::right_click_action`):

| 값 | 누가 | 빈땅 | 적 | 아군/자원 |
|----|------|------|----|-----------|
| 0 | 일반 건물 | 없음 | 없음 | 공장만 랠리(예외 처리로 2) |
| 1 | 대부분의 군대 | Move | AttackDefault | Follow / EnterTransport |
| 2 | 수송기·메딕 계열 | Move | Follow/Heal | Pickup / Enter / Heal |
| 3 | 제자리 공격 (벙커 밖 성큰, 버로우 럴커 등) | idle | AttackDefault | idle |
| 4 | (채취 특화) | Move 계열 | 채취 또는 1과 같음 | Gather |
| 5 | 일꾼 | Move | Attack 또는 Gather | Gather / Repair / Enter / 건설중 SCV 붙기 |
| 6 | 없음 | — | — | — |

일꾼이 미네랄/가스에 우클릭하면 채취, 미완성 테란 건물에 붙으면 건설, 손상 기계에 수리.

---

## 7. 전역 키 (유닛 커맨드 카드보다 먼저)

메뉴 키는 **먹되 창은 안 연다** (또는 무시). 실수로 게임 속도 키와 안 겹치게.

| 키 | 원작 | 우리 |
|----|------|------|
| 1–0 | 그룹 선택. 같은 키 두 번=그 그룹으로 화면 | `control_group` sub=1. 더블탭 시 카메라 |
| Ctrl+1–0 | 그룹 지정 | sub=0 |
| Shift+1–0 | 그룹에 추가 | sub=2 |
| Alt+1–0 | 그룹 선택 + 화면 | sub=1 + 카메라 |
| Ctrl+C / Alt+C | 선택 중심으로 화면 | 카메라만 |
| Shift+F2–F4 | 카메라 위치 저장 | UI만 (패킷 없음) |
| F2–F4 | 저장 위치로 | UI만 |
| Space | 마지막 경고 위치로 | 1차: 마지막 우클릭/피격 위치로 타협 가능. **원작 경고 시스템 없음 → 확인** |
| Tab | 미니맵 지형 켜/끄 | 미니맵 타일 on/off |
| Shift+Tab | 미니맵 동맹색 | 1차 생략 가능 |
| + / - | 싱글 배속 | 이미 있는 배속을 이 키로 옮긴다. 지금 `a`/`z`/`p`는 **해제** (원작 Attack/Patrol과 충돌) |
| Esc | 타겟/건설/생산 취소 | 모드 취소. 건물 선택 중이면 CancelConstruction/CancelTrain |
| Enter | 채팅 | 1차 무시 |
| F10, Alt+M, Alt+S, Alt+L, Alt+O, F11 | 메뉴들 | **범위 밖. 무시** |
| 화살표 | 카메라 | 유지 |
| O | (없음) | 경로 비교·범례 on/off |

컨트롤 그룹 번호: 키 `1` → `group_n=0`, 키 `0` → `group_n=9`. 슬롯 12기.

---

## 8. 공통 유닛 명령 (커맨드 카드)

카드는 **3행 3열**. 칸에 글자를 그린다. 원작 아이콘 GRP는 나중(MPQ `cmdicons.grp`).

대부분의 이동 유닛:

| 칸 (행,열) | 명령 | 키 | 모드 | 패킷 |
|------------|------|----|------|------|
| 0,0 | Move | M | Target | 0x15 Order=Move |
| 0,1 | Stop | S | 즉시 | 0x1A |
| 0,2 | Attack | A | Target | 0x15 Order=AttackMove 또는 유닛이면 Attack1 |
| 1,0 | Patrol | P | Target | 0x15 Patrol |
| 1,1 | Hold | H | 즉시 | 0x2B |
| 나머지 | 유닛 특수 | 아래 종족 표 | | |

건물은 Move/Attack이 없고 Rally/Train/Research.

| 명령 | 키 | 패킷 |
|------|----|------|
| Rally | R | 0x14 또는 0x15 RallyPointTile/Unit |
| Lift | L | 0x2F |
| Land | L (떠 있을 때) | 0x0C Land |
| Load | L | 우클릭/0x15 |
| Unload All | U | 0x28 |
| Cancel | Esc | 0x18 / 0x19 / 0x20 / 0x31 / 0x33 |

---

## 9. 테란 단축키

### 일꾼 건설 메뉴

**B 기본**

| 키 | 건물 |
|----|------|
| C | Command Center |
| S | Supply Depot |
| R | Refinery |
| B | Barracks |
| E | Engineering Bay |
| T | Missile Turret |
| A | Academy |
| U | Bunker |

**V 고급**

| 키 | 건물 |
|----|------|
| F | Factory |
| S | Starport |
| I | Science Facility |
| A | Armory |

애드온은 본 건물 선택 후 카드에서. 배치 클릭은 본채 오른쪽 타일.

| 본채 | 키 | 애드온 |
|------|----|--------|
| Command Center | C | Comsat Station |
| Command Center | N | Nuclear Silo |
| Factory | M | Machine Shop |
| Starport | C | Control Tower |
| Science Facility | C | Covert Ops |
| Science Facility | P | Physics Lab |

### 생산

| 건물 | 키 | 생산 |
|------|----|------|
| Command Center | S | SCV |
| Barracks | M | Marine |
| Barracks | F | Firebat |
| Barracks | C | Medic |
| Barracks | G | Ghost |
| Factory | V | Vulture |
| Factory | T | Siege Tank |
| Factory | G | Goliath |
| Starport | W | Wraith |
| Starport | D | Dropship |
| Starport | V | Science Vessel |
| Starport | B | Battlecruiser |
| Starport | Y | Valkyrie |
| Reaver 아님 | | 테란 없음 |
| Nuclear Silo | N | Nuke (장전) |

패킷: 유닛 `Train` 0x1F, 인터셉터/스캐럽 계열 0x27, 애드온 `MakeAddon` 0x0C.

### 유닛 특수

| 유닛 | 키 | 명령 | 타겟? |
|------|----|------|-------|
| SCV | G | Gather | O |
| SCV | C | Return cargo | X |
| SCV | R | Repair | O |
| SCV | B / V | 건설 메뉴 | 메뉴 |
| Marine / Firebat | T | Stim | X |
| Medic | R | Restoration | O |
| Medic | F | Optical Flare | O |
| Medic | (우클릭) | Heal | O |
| Ghost | C | Cloak/Decloak | X |
| Ghost | K | Lockdown | O |
| Ghost | N | Nuclear Strike | O |
| Vulture | I | Spider Mines | O |
| Siege Tank | E | Siege / Tank 토글 | X |
| Wraith | C | Cloak | X |
| Science Vessel | D | Defensive Matrix | O |
| Science Vessel | E | EMP | O |
| Science Vessel | I | Irradiate | O |
| Battlecruiser | Y | Yamato | O |
| Dropship | L / U | Load / Unload all | O/X |
| Comsat | S | Scanner Sweep | O |
| Missile Turret / Bunker | A/S | Attack/Stop | |
| Bunker | U | Unload | X |
| Flying building | L | Land (Place) | 타일 |

탱크 Siege 키 **E**: 영문 1.16 기준으로 적는다. 다르면 표만 고친다.

---

## 10. 프로토스 단축키

### 프로브 건설

**B 기본**

| 키 | 건물 |
|----|------|
| N | Nexus |
| P | Pylon |
| A | Assimilator |
| G | Gateway |
| F | Forge |
| C | Photon Cannon |
| Y | Cybernetics Core |

**V 고급**

| 키 | 건물 |
|----|------|
| R | Robotics Facility |
| S | Stargate |
| C | Citadel of Adun |
| T | Templar Archives |
| B | Robotics Support Bay |
| O | Observatory |
| F | Fleet Beacon |
| A | Arbiter Tribunal |

### 생산

| 건물 | 키 | 생산 |
|------|----|------|
| Nexus | **E** | Probe (P는 Patrol이라 E) |
| Gateway | Z | Zealot |
| Gateway | D | Dragoon |
| Gateway | T | High Templar |
| Gateway | K | Dark Templar |
| Robotics | S | Shuttle |
| Robotics | V | Reaver |
| Robotics | O | Observer |
| Stargate | S | Scout |
| Stargate | Q | Corsair |
| Stargate | A | Arbiter |
| Stargate | C | Carrier |
| Carrier | I | Interceptor (0x27) |
| Reaver | C | Scarab (0x27) **확인: C vs S** |

### 유닛 특수

| 유닛 | 키 | 명령 |
|------|----|------|
| Probe | G / C / B / V | Gather / Return / 건설 |
| High Templar | T | Psionic Storm (Target) |
| High Templar | L | Hallucination (Target) **확인: L vs C** |
| High Templar | R | Archon Warp |
| Dark Templar | K | Dark Archon Meld |
| Dark Archon | F | Feedback |
| Dark Archon | C | Mind Control |
| Dark Archon | E | Maelstrom |
| Arbiter | R | Recall |
| Arbiter | T | Stasis |
| Corsair | D | Disruption Web |
| Shuttle | L / U | Load / Unload |
| Reaver / Carrier | A | Attack |
| Photon Cannon | A / S | Attack / Stop |
| Shield Battery | (우클릭) | Recharge |

---

## 11. 저그 단축키

저그 일꾼은 **B만** (V 없음).

| 키 | 건물 |
|----|------|
| H | Hatchery |
| E | Extractor |
| C | Creep Colony |
| S | Spawning Pool |
| V | Evolution Chamber |
| D | Hydralisk Den |
| I | Spire |
| Q | Queen's Nest |
| N | Nydus Canal |
| U | Ultralisk Cavern |
| F | Defiler Mound |

모프: Hatchery **L** Lair, Lair **H** Hive, Spire **G** Greater Spire, Creep Colony **S** Sunken / **O** Spore, Hydra **L** Lurker Egg, Muta **G** Guardian / **D** Devourer.

### 라바 (해처리 S = Select Larva)

| 키 | 유닛 |
|----|------|
| D | Drone |
| Z | Zergling |
| O | Overlord |
| H | Hydralisk |
| M | Mutalisk |
| S | Scourge |
| Q | Queen |
| U | Ultralisk |
| F | Defiler |

인페스티드 CC: **F** Infested Terran.

### 유닛 특수

| 유닛 | 키 | 명령 |
|------|----|------|
| Drone | G / C / B | Gather / Return / Build |
| 버로우 가능 | U | Burrow / Unburrow |
| Hydralisk | L | Morph Lurker |
| Mutalisk | G / D | Guardian / Devourer |
| Queen | I | Infest CC |
| Queen | B | Spawn Broodling |
| Queen | E | Ensnare |
| Queen | C | Parasite **확인** |
| Defiler | C | Consume |
| Defiler | E | Plague |
| Defiler | D | Dark Swarm |
| Overlord | L / U | Load / Unload |
| Hatchery | S | Select Larva |
| Hatchery | R | Rally |
| Hatchery | B | Research Burrow **확인** |
| Nydus | N | Place exit (Place 모드) |

---

## 12. 업그레이드 / 리서치 키

건물 선택 중. 값이 기억과 다르면 표만 고친다.

### 테란

| 건물 | 키 | 내용 |
|------|----|------|
| Academy | U | U-238 Shells |
| Academy | T | Stim Packs |
| Academy | R | Restoration |
| Academy | O | Optical Flare |
| Academy | D | Caduceus Reactor |
| Eng Bay | W | Infantry Weapons |
| Eng Bay | A | Infantry Armor |
| Armory | W | Vehicle Weapons |
| Armory | P | Ship Weapons |
| Armory | A | Vehicle Armor |
| Armory | H | Ship Armor **확인: H vs S** |
| Machine Shop | I | Spider Mines |
| Machine Shop | S | Siege Mode |
| Machine Shop | C | Charon Boosters |
| Control Tower | C | Cloaking Field |
| Control Tower | A | Apollo Reactor |
| Covert Ops | L | Lockdown |
| Covert Ops | C | Personnel Cloaking |
| Covert Ops | O | Ocular Implants |
| Covert Ops | M | Moebius Reactor |
| Physics Lab | Y | Yamato |
| Physics Lab | C | Colossus Reactor |
| Science Facility | T | EMP |
| Science Facility | I | Irradiate |
| Science Facility | T | Titan Reactor? **겹침. 확인** |

### 프로토스

| 건물 | 키 | 내용 |
|------|----|------|
| Forge | W / A / P | Ground Weap / Armor / Plasma Shields |
| Cyber Core | A / W / S | Air Weap / Air Armor / Singularity Charge |
| Citadel | L | Leg Enhancements |
| Archives | T / H / K | Storm / Hallucination / Khaydarin Amulet |
| Archives | D | Maelstrom research? **확인** |
| Support Bay | S / C / G | Scarab Damage / Reaver Capacity / Gravitic Drive |
| Fleet Beacon | C / A / G / D | Carrier Cap / Apial / Gravitic Thrusters / Disruption Web |
| Tribunal | R / T / K | Recall / Stasis / Khaydarin Core |
| Observatory | S / G | Sensor Array / Gravitic Booster |

### 저그

| 건물 | 키 | 내용 |
|------|----|------|
| Hatch/Lair/Hive | B | Burrow |
| Hatch/Lair/Hive | V | Ventral Sacs (오버로드 수송) **확인: 해처리 vs 레어** |
| Hatch/Lair/Hive | A | Antennae |
| Hatch/Lair/Hive | P | Pneumatized Carapace |
| Pool | M / A | Metabolic Boost / Adrenal Glands |
| Den | M / G / L | Muscular Augments / Grooved Spines / Lurker Aspect |
| Spire | A / C | Flyer Attacks / Flyer Carapace |
| Evo Chamber | M / A / S | Melee / Armor / Missile Attacks |
| Queen's Nest | G / E / P / B | Gamete Meiosis / Ensnare / Parasite / Spawn Broodling |
| Defiler Mound | E / G / P | Consume? / Metasynaptic / Plague **확인** |
| Ultra Cavern | A / C | Anabolic Synthesis / Chitinous Plating |

리서치 패킷: `Invent` 0x30, 업글 `Upgrade` 0x32, 취소 0x31 / 0x33.

---

## 13. 엔진 액션 ID (OpenBW `actions.h`)

UI가 만들 패킷. 앞 바이트는 BWAPI `BWCommand<id>`.

| hex | 이름 | 페이로드 |
|-----|------|----------|
| 0x09 | Select | u8 count, u16 unit_id × n |
| 0x0A | Shift select | 같음 |
| 0x0B | Deselect | 같음 |
| 0x0C | Build / Land / Addon / Nydus | u8 order, u16 tilex, u16 tiley, u16 unit_type |
| 0x14 | Right click (기본 명령) | i16 x, i16 y, u16 target, u16 target_type, u8 queued |
| 0x15 | Order (A/M/P 등) | i16 x, i16 y, u16 target, u16 target_type, u8 order, u8 queued |
| 0x18 | Cancel construction | |
| 0x19 | Cancel morph | |
| 0x1A | Stop | u8 queued |
| 0x1B / 0x1C | Carrier / Reaver stop | |
| 0x1E | Return cargo | u8 queued |
| 0x1F | Train | u16 unit_type |
| 0x20 | Cancel train | u16 slot |
| 0x21 / 0x22 | Cloak / Decloak | |
| 0x23 | Unit morph | u16 type |
| 0x25 / 0x26 | Unsiege / Siege | u8 queued |
| 0x27 | Train fighter | |
| 0x28 / 0x29 | Unload all / Unload one | |
| 0x2A / 0x5A | Archon / Dark Archon | |
| 0x2B | Hold | u8 queued |
| 0x2C / 0x2D | Burrow / Unburrow | |
| 0x2E | Cancel nuke | |
| 0x2F | Lift | |
| 0x30 / 0x31 | Research / Cancel research | u8 tech |
| 0x32 / 0x33 | Upgrade / Cancel upgrade | u8 upgrade |
| 0x34 | Cancel addon | |
| 0x35 | Building morph | u16 type |
| 0x36 | Stim | |
| 0x13 | Control group | u8 sub, u8 group_n |
| 0x58 | Minimap ping | (1차 생략 가능) |

`0x13` sub: `0` 지정, `1` 선택, `2` 추가.

---

## 14. 내부 이벤트 (코드 이름)

구현 때 이 이름만 쓴다.

| 이벤트 | 언제 | 결과 |
|--------|------|------|
| `SelectUnits` | 박스/클릭 끝 | 0x09 + UI 선택 원 |
| `IssueDefault` | 우클릭 Idle | 0x14 |
| `EnterTarget(cmd)` | A/M/P/G/마법 키 또는 카드 | 커서 모드 Target |
| `IssueTargeted` | Target에서 좌클릭 | 0x15 등, Idle로 |
| `EnterBuildMenu(basic\|adv)` | B / V | 카드가 건물 목록 |
| `EnterPlace(unitType)` | 건물 키 | 고스트, Place |
| `PlaceBuilding` | Place에서 좌클릭 | 0x0C, 저그/프로토스/테란 규칙 엔진에 맡김 |
| `CancelMode` | Esc / 우클릭 | Idle |
| `Train(type)` | 생산 키 | 0x1F |
| `Research(tech)` / `Upgrade(upg)` | 리서치 키 | 0x30 / 0x32 |
| `GroupAssign/Recall/Add` | Ctrl/키/Shift+숫자 | 0x13 |
| `CameraPan` | 가장자리, 화살표, 미니맵, 휠드래그 | 상태만 |
| `DrawPathOverlay` | 매 프레임, 선택 유닛 | 상자·S/E·구간 선·이전 경로 유령·말풍선 |

---

## 15. 경로 오버레이 (이 저장소 목적)

선택 유닛에만. 용어는 `path-follow-explained.html`과 같다. 원작 화보가 아니라 **엔진이 한 일**이 보여야 한다.

### 15.1 맵에 그릴 것

| 그림 | 데이터 | 그리는 법 |
|------|--------|-----------|
| 충돌 상자 | 위치+크기 | 얇은 박스. 색은 상태 팔레트 |
| 목적지 | `move_target` | 유닛에서 목적지까지 점선. 끝은 작은 X |
| 가까운 점 목록 | `short_path` | 점마다 작은 원. 점과 점을 **다른 톤의 짧은 선**으로 잇는다. 지난 점(index < current)은 더 흐리게 |
| 다음 점 | `path->next` | 가장 큰 원 + 짧은 화살 |
| 경로 시작 | `path->source` 또는 short_path[0] | 속이 빈 큰 원 + `S` |
| 경로 끝 | `path->destination` / 마지막 점 | 속이 찬 큰 원 + `E` |
| 먼 리전 | `long_path` 중심 | 흐린 다이아몬드. 현재 리전만 조금 더 밝게 |
| 막힘 숫자 | `pathing_collision_counter` | 상자 옆에 숫자 |

부분 경로가 한 리본으로 붙으면 실패다. 각 짧은 선·각 점·시작·끝·다음 점이 따로 보여야 한다.

### 15.2 이전 경로 vs 새 경로 (켜고 끌 수 있음)

`path->creation_frame`이 바뀌면 점 목록이 새로 짜인 것이다.

- 유닛마다 **직전 스냅샷**을 하나 보관 (short_path, next, source, destination, creation_frame).
- 기본: 선택 유닛에 비교 ON. 키 `O`로 끔.
- 이전 경로: 회색 점선, 작은 `s`/`e`.
- 지금 경로: 상태 색 실선, `S`/`E`. 지금 경로가 위에.
- 스냅샷이 없으면 유령 경로를 그리지 않음 (첫 탐색).

언덕에서 다시 짜기가 일어났는지를 이 비교로 본다.

### 15.3 말풍선 (클릭한 유닛)

**주 선택**(묶음의 첫 유닛, 또는 마지막 좌클릭 유닛) 머리 위.

1. 심볼 (8×8 근처 팔레트 도형)
2. 짧은 한글 캡션 (아래 표. `path-follow-explained.html` 용어)
3. 숫자 한 줄: `막힘=n  나이=t/150` (나이는 점 목록 프레임. 옆걸음 시작이 아님)

캡션은 raw enum 이름이 아니다. 상태 + 막힘 카운터 + 점 목록 나이로 **왜 서 있는지**를 고른다.

| 우선 | 조건 | 심볼 | 캡션 | 색 |
|------|------|------|------|----|
| 1 | `UM_SlidePrep` / `UM_SlideFree` / `UM_GetFree` / `UM_ForceMoveFree` / `UM_TerrainSlide` | 대각 `/` | 옆걸음 | 청록 |
| 2 | `UM_FixTerrain` | 벽돌 `#` | 지형에 막힘 | 주황 |
| 3 | `UM_FixCollision` | 부딪침 `X` | 쿵 (유닛) | 노랑 |
| 4 | `UM_WaitFree` | 멈춤 `...` | 앞기에 막혀 대기 | 보라 |
| 5 | `UM_FollowPath` 이고 막힘 카운터 >= 1 | 멈춤 `...` | 추종·앞기 대기 | 보라 |
| 6 | `UM_Repath` / `UM_RepathMovers` / `UM_AnotherPath` / `UM_RetryPath` / `UM_StartPath` | 별 `*` | 다시 짜기 | 주황 |
| 7 | 점 목록 나이 >= 150 이고 방금 목록이 바뀜 | 시계 | 나이 150, 목록 폐기 후 재탐색 | 주황 |
| 8 | `UM_FollowPath` / `UM_ScoutPath` | 화살 `>` | 추종 | 초록 |
| 9 | `UM_FailedPath` / `UM_AtMoveTarget` / `UM_AtRest` | 네모 | 도착 처리 / 정지 | 빨강 |
| 10 | 그 외 | `?` | 엔진 상태 이름 | 회색 |

나머지 선택 유닛은 심볼만. 주 선택만 말풍선 전문.

미니맵 위에 범례 (심볼+캡션). 키 `O`로 비교와 범례를 같이 끈다.

### 15.4 데이터 훅

`BW::Unit` 스냅샷. 공식 `UnitInterface` 가상함수는 추가하지 않는다.

- `hasPath`, `creation_frame`, `source`, `destination`, `next`
- `short_path[]` + `current_short_index`
- `long_path` 중심들 + `current_long_index`
- `movement_state`, `pathing_collision_counter`
- `last_collision_unit` 인덱스

그리기는 OpenBW UI / GameUpdate에서 `BW::Unit`을 직접 읽는다.

---

## 16. 구현 순서 (승인 후)

한 단계가 끝날 때마다 로스트템플에서 손으로 확인한다.

| 단계 | 끝나면 할 수 있는 것 |
|------|----------------------|
| 0. 빌드·실행 | `bwapi-run`에서 로스트템플이 뜬다. 휴먼 모듈(UserInput) |
| 1. HUD | 자원, 선택 이름/HP, 빈 3×3 카드, 미니맵 유지 |
| 2. 선택을 게임에 연결 | 드래그한 드라군이 실제로 `action_st.selection` |
| 3. 우클릭 이동 | 12시 언덕에 걸어간다. 휠클릭이 팬 |
| 4. A/S/M/H/P + Esc | 어택땅, 정지, 홀드. `+`/`-` 배속. 옛 `p` 일시정지 제거 |
| 5. 일꾼 B/V + 배치 | 파일런/게이트. 고스트 타일 |
| 6. 생산 키 | 게이트웨이 D 드라군 |
| 7. 그룹 1–0 | Ctrl+1 지정 |
| 8. 종족 특수 | 시즈, 스톰, 버로우 등 남은 카드 |
| 9. 경로 점 훅 | `short_path` 폴리라인 |

0–4면 언덕 꼬임 테스트가 가능하다. 5–8이 “기본 게임 인터페이스”. 9가 본 목적.

---

## 17. 파일 (예정)

| 경로 | 역할 |
|------|------|
| `overlay/play_commands.h` | 위 표를 데이터로. 유닛타입 → 버튼 목록 |
| `overlay/play_commands.cpp` | `button_for_hotkey(unit, key)` |
| `overlay/tests/test_play_commands.cpp` | 드라군 A=Attack, 프로브 E≠Probe 등 |
| `openbw/ui/play_input.h` | 모드 기계, 히트테스트 |
| `bwapi/.../BWData.cpp` | UI→`input_action` 큐, mouse/key 상태 |
| `overlay/PathOverlay` | UserInput 켜는 얇은 모듈 + 경로 그리기 |

공식 `BWAPI::Unit` 가상함수는 안 늘린다.

---

## 18. 검토 체크 (여기 답해 주면 됨)

표에서 **확인**이라고 적은 것:

1. 시즈 탱크 토글 키가 정말 **E**인가.
2. 하이템플러 Hallucination이 **L**인가 **C**인가.
3. 리버 스캐럽이 **C**인가.
4. 퀸 Parasite가 **C**인가.
5. 해처리 Burrow 리서치가 **B**인가.
6. 아머리 함선 장갑 키가 **H**인가 **S**인가.
7. Science Facility EMP와 Titan Reactor 키 충돌.
8. Space = 원작 “마지막 경고”. 경고 시스템이 없으면 무엇을 대신할지 (마지막 피격 / 그냥 끄기).
9. 빈땅 좌클릭이 선택을 유지하는 것(원작)을 그대로 둘지.
10. 커맨드 카드를 원작 3×3 배치까지 맞출지, 키만 맞추고 칸 순서는 느슨히 할지.

범위:

- 마법 타겟팅·건물 애드온·저그 모프까지 **한 번에** 넣을지, 0–4(이동) 먼저 넣고 5–8을 다음 패치로 둘지.

기본 제안: **키·마우스는 표 전부 데이터로 넣고**, 코드는 **0–4를 먼저 살린 뒤** 5–8을 같은 테이블로 연다. 빠진 키는 이 파일만 고치면 된다.
