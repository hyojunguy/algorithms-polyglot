# 재출제 문제 입출력 스키마

`spec/SCHEMAS.md`와 같은 규칙. 모든 정수는 64비트 안에 들어가고, 출력에 부동소수는 없다.
빈 결과는 `[]`이며 `null`이 아니다. 인덱스는 전부 0-기반이고 입력에 나온 순서를 가리킨다.

## "사전순 최소"가 길이가 다른 후보를 비교할 때

인덱스 목록 두 개의 길이가 다르고 짧은 쪽이 긴 쪽의 접두사일 때(`[0,2]` vs `[0,2,5]`), 이 저장소는
**긴 쪽을 작다고 본다.** 즉 없는 자리를 어떤 실제 인덱스보다 큰 것으로 취급한다 — 공짜로 넣을 수
있는 인덱스가 있으면 넣는다는 뜻이다.

문자열 접두사 규칙(`"ab" < "abc"`)의 **반대**라서 명시한다. 이미 6개 언어가 합의한
`knapsack-01`·`subset-sum-dp`가 이 관례로 동작하고 있어서 그쪽에 맞췄다. 가치가 0인 물건이나
비용이 같은 분할이 있을 때 실제로 갈리는 지점이고, 안 적어두면 언어마다 다르게 읽는다.

`p-warehouse-pack`과 `p-typeset-lines`에 적용된다.

---

## `p-signal-decay` — 신호 감쇠쌍

```jsonc
input:  {"strength": [int]}          // 시간순, 0 <= s <= 10^9, n <= 200000
output: {"pairs": int}               // i < j 이고 strength[i] >= 2 * strength[j] 인 쌍의 수
```

`strength[j] == 0`이면 `strength[i] >= 0`은 항상 참이므로 앞의 모든 원소가 쌍을 이룬다.
곱하기 2는 64비트에서 넘치지 않는다(입력 상한이 10^9).

---

## `p-kiln-schedule` — 가마 예약

```jsonc
input:  {"jobs": [[start, end]], "cooldown": int}   // start < end, cooldown >= 0
output: {"count": int, "chosen": [int]}             // 선택한 job 인덱스, 오름차순
```

작업 `a` 다음에 `b`를 넣으려면 `b.start >= a.end + cooldown`.

**타이브레이크 — 절차로 정의한다.** `(end, start, index)` 오름차순으로 정렬한 뒤, 앞에서부터
`start >= lastEnd + cooldown`인 것을 탐욕적으로 고른다. 나온 인덱스를 오름차순으로 출력한다.

⚠️ 이건 "선택 인덱스 수열이 사전순 최소"와 **같지 않다.** 초판은 그렇게 적었는데 틀렸다.
반례: `jobs=[[7,12],[6,9],[7,12]], cooldown=3` — 셋 다 서로 배타적이라 최대 개수는 1이고,
사전순 최소는 `[0]`이지만 위 절차는 가장 먼저 끝나는 `[1]`을 낸다. 구현자가 무작위 1,500회로
재보니 **41%에서 갈렸다.**

절차 쪽을 정본으로 삼는 이유는 그게 6개 언어에서 재현 가능한 유일한 정의이기 때문이다. 진짜
사전순 최소를 요구하면 최대 개수를 유지하는 모든 선택지를 뒤져야 해서 그리디가 아니게 되고,
`interval-scheduling`(이미 6개 언어가 합의한)의 타이브레이크도 같은 방식으로 절차 정의다.

---

## `p-transfer-fare` — 환승 요금

```jsonc
input:  {"n": int, "edges": [[u, v, line, cost]], "transfer": int,
         "source": int, "target": int}
output: {"cost": int}     // 도달 불가면 -1
```

무향 간선. `line`은 노선 id(정수). 간선을 탈 때 `cost`를 내고, **직전에 탄 간선의 `line`과
다르면** 추가로 `transfer`를 낸다. 출발지에서 첫 간선을 탈 때는 환승비가 없다.
같은 `(u,v)` 사이에 노선이 다른 평행 간선이 있을 수 있다.

---

## `p-typeset-lines` — 조판

```jsonc
input:  {"widths": [int], "line_width": int}   // 각 단어 폭, 0 < w <= line_width
output: {"cost": int, "breaks": [int]}         // breaks[k] = k번째 줄의 첫 단어 인덱스
```

한 줄에 연속한 단어들을 넣고 단어 사이에는 폭 1의 공백이 **정확히 하나** 들어간다. 줄의
사용 폭이 `line_width`를 넘으면 안 된다. 남는 칸을 `slack`이라 할 때 줄 비용은 `slack^3`이고,
**마지막 줄의 비용은 0**이다. 총비용 최소.

**타이브레이크**: 최소 비용이 여럿이면 `breaks`가 **사전순으로 가장 작은** 것.
`breaks[0]`은 항상 0. 단어가 없으면 `{"cost": 0, "breaks": []}`.

---

## `p-warehouse-pack` — 창고 적재

```jsonc
input:  {"items": [[weight, value, category]], "capacity": int}
output: {"value": int, "chosen": [int]}    // 인덱스 오름차순
```

각 카테고리에서 **최대 한 개**만 담을 수 있다. 무게 합이 `capacity` 이하이면서 가치 합 최대.

**타이브레이크**: 최대 가치가 여럿이면 **인덱스 수열이 사전순으로 가장 작은** 것.
(즉 앞쪽 인덱스를 포함할 수 있으면 포함한다.)

---

## `p-ribbon-cut` — 리본 자르기 *(gap: 정답 이분탐색)*

```jsonc
input:  {"ribbons": [int], "pieces": int}   // 길이 >= 1, pieces >= 1
output: {"length": int}                     // 불가능하면 0
```

각 리본을 정수 길이로 잘라 **길이가 모두 같은** 조각을 `pieces`개 이상 만든다. 조각 길이는
1 이상의 정수이고 자투리는 버린다. 가능한 최대 길이.

---

## `p-tower-shadow` — 탑 그림자 *(gap: 모노토닉 스택)*

```jsonc
input:  {"heights": [int]}
output: {"blocked": [int]}   // blocked[i] = i를 가리는 가장 가까운 오른쪽 탑까지의 거리, 없으면 0
```

`i`를 가리는 탑은 `j > i` 이면서 `heights[j] > heights[i]` 인 가장 작은 `j`. 거리는 `j - i`.
**같은 높이는 가리지 못한다**(순증가만).

---

## `p-ledger-merge` — 원장 병합 *(gap: 유니온 파인드)*

```jsonc
input:  {"aliases": [string], "links": [[int, int]]}   // links는 aliases 인덱스 쌍
output: {"groups": [[string]]}
```

`links`로 이어진 별칭들은 같은 사람이다. 이어지지 않은 별칭도 혼자서 한 그룹이다.

**정렬 규칙(둘 다 강제)**: 각 그룹 안의 별칭은 **사전순 오름차순**. 그룹들끼리는 **각 그룹의
첫 별칭(= 사전순 최소)** 기준 오름차순. 별칭 문자열은 중복되지 않는다.
