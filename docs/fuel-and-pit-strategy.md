# Fuel and pit strategy

[Documentation](README.md) · [Overlay reference](overlays.md) · [Track Map](track-map.md)

**On this page:** [Consumption](#consumption-learning) · [Fuel plan](#reading-the-fuel-plan) · [Reserve](#fuel-reserve) · [Refuel shortcut](#refuel-shortcut) · [Finish forecasts](#finish-forecasts) · [Opponent fuel](#opponent-fuel-end-and-save) · [Pit exit](#pit-exit-estimate) · [Limits](#limits-to-keep-in-view)

> [!IMPORTANT]
> Your current fuel is measured. Remaining distance, competitor range and pit exit positions are **forecasts**. Their assumptions matter most near a lap boundary or a fuel limit.

## Consumption learning

RaceMate measures fuel used between line crossings. A sample must be a complete lap at racing speed. The first partial lap, caution laps, pit laps, out laps, refueling and replay footage do not count toward the average. History resets when the session or car changes; the one exception is **QUALI**, the qualifying maximum, which stays for the race of the same event in the same car. It is kept in memory only: after RaceMate restarts it shows **—** until another qualifying lap.

By default the **average of the last 10 counted laps** drives range, refuel requirements, the pit window and targets. It can operate with fewer than ten samples: **AVG 10 (3)** means only three eligible laps have been collected. The reduced sample count is shown in gray.

Choose **Settings → Fuel strategy → Fuel use per lap**. **Avg 10** smooths out individual laps. **Avg 5** responds sooner to a change in pace or fuel saving. **Manual** reveals the **Manual consumption** slider, from 0.50 to 10.00 litres per lap in steps of 0.05. It applies from the first lap and stays until you change it. The Fuel Calculator highlights the selected average only when using measured consumption.

Consumption figures can also show the last lap, 3-lap and 5-lap averages, race average, minimum and maximum. These are selectable display figures; choosing a different visible figure does not replace the planning basis.

If live telemetry skips more than two seconds, RaceMate excludes the affected lap from consumption learning. Earlier valid samples remain available. A refuel during that gap could otherwise make a lap look unusually economical.

If consumption stays empty, finish complete green laps without visiting the pits or refueling. A blank value after a session/car change is expected until new valid evidence exists.

## Reading the fuel plan

<p align="center">
  <img src="images/fuel-save.png" alt="Fuel panel 1.2 L short of the finish: refuel in orange with the alternative to save 0.09 L a lap, an open pit window and per-lap targets" width="440"><br>
  <sub>1.2 L short of the finish: one stop for +1.2 L, or 0.09 L less per lap; the <b>Target</b> row shows the same as a per-lap limit.</sub>
</p>

| Element | How to use it |
| --- | --- |
| Tank and range | Compare current fuel with the range calculated from learned consumption |
| Tank bar | The hatched portion represents fuel missing to the finish; the finish mark shows the requirement |
| Refuel to finish | Required additional fuel, including the [reserve](#fuel-reserve) if you set one |
| Orange refuel value | The required fuel can fit in the tank |
| Red refuel value | The requirement exceeds one tank's capacity |
| Pit window | Earliest and latest stop lap under the current plan |
| Timeline | One block per lap of a full-tank stint; current lap yellow, feasible window green |
| Targets | The maximum fuel per lap for the stated stop or finish objective |

The target normally reaches the latest stop, or the finish when no stop is required. **One lap longer**, **Two laps longer** and **One lap shorter** show the per-lap limits for adjacent objectives.

The finish forecast counts no stops still to come. Before the leader has made a stop it must make, the race can run a lap shorter than the forecast, especially when **Time left at leader's final lap** is shorter than a pit stop takes. The **One lap shorter** card shows what to add then: one lap's fuel less at the 10-lap average, or the fuel to spare at the finish when that is enough. It is a module of its own, on by default.

With a pit window open, each target row also shows the fuel to add when you stop on its lap, in orange, such as **+9.4 L**: arriving with the tank empty at that per-lap limit, the fuel for the laps from there to the finish, at the 10-lap average and at most a full tank. Stopping a lap later leaves a lap less to fuel for, so the amount goes down by about one lap's fuel per row. Switch it in the expanded **Target** row; it is on by default.

**QUALI** among the consumption figures is the most fuel a counted lap took in this event's qualifying, in this car. It stays for the race of the same event, as a cautious figure for planning; practice laps don't count towards it. Until you have driven a qualifying lap it shows **—**.

Outside races (practice, qualifying, test drives) there is no finish to plan for. The targets then count the laps the fuel in the tank lasts at the 10-lap average, to the line: **12 laps on fuel · L15** means the tank reaches the end of lap 15. The rows next to it, named by their lap count, show the most fuel per lap that still makes one lap less, one more or two more, for example **13 laps · max 3.11 L/lap · −3 %**. In the strip layout, **TARGET** becomes **ON FUEL** with the lap count.

When no stop is needed, **Refuel to finish** changes to fuel expected **at the finish**. For example, `+10.8 L` is a surplus, and the Stops Needed pill reads **NO STOP · +10.8 L**. The spare part of the tank bar is green. A small shortfall, up to a tenth of average consumption, can add an alternative such as `or save 0.09 L/lap`.

<p align="center">
  <img src="images/fuel-surplus.png" alt="Fuel Calculator showing a predicted fuel surplus at the finish" width="440">
</p>

Refuel numbers contain no margin beyond the reserve you set. They change with learned consumption, pace, race distance and the observed field; allow for that uncertainty when deciding a real fuel load.

## Fuel reserve

**Settings → Fuel strategy → Reserve at the finish** keeps fuel in the tank when you take the flag. Choose **Litres** or **Laps**, then set the amount on the **Reserve** slider: −10 to +10 L in half litres, or −5 to +5 whole laps at the consumption you plan with. None is the default. Switching the unit keeps the number, laps rounded to whole ones. The reserve is fuel you still need, like extra distance after the finish:

- **Refuel to finish** and **Needed** include it. The card says `incl. 2.0 L reserve`, and the tank bar's legend shows `Needed 44.3 L · reserve 2.0 L`.
- The pit window, the stops needed and the fuel to add at a stop count with it, so a narrow finish can need a stop that it would not need without a reserve.
- The targets to the finish leave it in the tank; targets to a stop do not, because you arrive at the box with the tank empty.
- **At finish** and **NO STOP · +x L** count what is spare **above** the reserve.

Below zero, you plan to arrive with that much less: fuel you expect to save on the way, or a finish on fumes. Refuel and the pit window then count with less, the window opens earlier, and a narrow finish can need no stop. The card says `incl. −1.0 L reserve`. Where no stop is needed but you would arrive short at your consumption, the card shows **TO SAVE** in orange with the litres and the litres per lap to save, instead of a spare at the finish; **At finish** and **NO STOP** then show the fuel actually left, below zero.

Outside races, the laps on fuel ignore the reserve.

## Refuel shortcut

<kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>Shift</kbd> + <kbd>F</kbd>, or a button on your wheel assigned under **Settings → Shortcuts**, enters the Fuel Calculator's refuel in iRacing's pit menu, rounded up to whole litres:

- While more stops are to come and the pit window is open, a full tank, so the stop fills it whenever you come in.
- At the last stop, the shortfall to the finish; it stays the same while you drive on.
- Otherwise too the shortfall to the finish, with your [reserve](#fuel-reserve), at the consumption you plan with.
- With enough fuel to finish it unticks the fuel in the pit menu.

In Preview the shortcut only displays the amount. During live driving it requires current telemetry. If **NO DATA** appears, the shortcut cannot send a command.

The shortcut works while you are in the car. The refuel card and the Adjustments overlay first show the request, for example `48 L sent`, then `48 L set` once the pit menu confirms it. If the menu holds another amount, you see that amount. RaceMate does not try again by itself. Before enough laps are counted it says `waiting for laps` and sets nothing. iRacing caps the fuel at what fits in the tank. The amount stays as set; press the shortcut again after the plan has changed.

## Finish forecasts

Where each car is within its lap comes from iRacing's estimate (`CarIdxEstTime`) on its class's reference lap, not on the car's own best lap. RaceMate projects the overall leader to the flag, then predicts the reference car's first eligible crossing after that finish. This includes multiclass lapping and observed pace. Future pit stops are not automatically assumed. A leader already in the pits can contribute an estimated **remaining** loss from that active visit.

| Metric | Meaning |
| --- | --- |
| Leader projected race distance | Fractional total leader laps at time expiry; at the finish for a lap-limited race |
| Time left at leader's final lap | Projected race-clock time remaining when that leader starts the final lap |
| Current / Expected Final Lap | Current and rounded finishing lap for your car or the watched car |
| Estimated Laps Remaining | Remaining distance for the reference car |
| Leader lap / Leader projected distance | The overall leader's current lap alongside its fractional projection, for example `Leader lap 70 / 86.70` |

The Fuel Calculator module **Your laps at finish** (off by default) shows the lap your car finishes on. When that is fewer laps than the leader, as when you are lapped, it adds in orange how many fewer, for example `2 laps fewer than leader`; in the strip layout it takes two cells, **YOUR LAPS 85** and **VS LEADER −2 laps**, or **lead lap** in green on the leader's lap. Refuel, Needed and the pit window are calculated from your own laps, not the leader's.

In a multiclass race the leader is the overall leader, usually in the fastest class. Expand **Leader projected race distance** or **Your laps at finish** and turn on **Leader of your class** to count from P1 of your own class instead. The setting applies to both modules. The strip then shows **CLASS P1** and **VS CLASS P1**, and the panel shows **Class leader laps at finish** and `laps fewer than class leader`. The race still ends when the overall leader takes the flag; only the comparison changes. Header and footer metrics and Race Control keep the overall leader.

The current lap keeps counting with your car while a teammate drives it.

The leader metrics work before your fuel consumption is learned. They are available in [supported headers and footers](layouts-and-settings.md#headers-and-footers), as separate Fuel Calculator modules and as optional race information in Race Control.

### Why a fractional lap matters

<details>
<summary><b>Example with 13 seconds left</b></summary>

Suppose the leader's pace is 162.5 seconds and its projected distance at expiry is `19.08 laps`. The leader is projected to start lap 20 with roughly **13 seconds** on the clock. That is a forecast at current pace, not confirmation that the white flag has been shown.

A sufficiently long stop can remove that extra lap for the current leader. Another contender may still reach the line before expiry and preserve the longer race, so subtracting one lap based on one car alone is unreliable.

The [leader-stop scenarios document](leader-stop-scenarios.md) describes a proposed explicit assumption model. That proposal is **not an available scenario selector** in the current interface.

</details>

## Opponent fuel: END and SAVE

The optional **Fuel to finish (FUEL)** column is available independently in Relative, Standings and Race Control.

| Cell | Interpretation |
| --- | --- |
| Green END | The model's normal full-tank range is enough |
| Yellow SAVE | Finishing falls within the configured additional fuel-saving allowance |
| Blank | Insufficient modeled range or unavailable/unsupported evidence |

Under **Settings → Opponent fuel estimate**, **Extra laps from fuel saving** ranges from 0 to 10 laps and defaults to **+3**. RaceMate converts that allowance to time using your pace. It affects yellow SAVE only. Green END still uses normal full-tank range.

This is not a measurement of another car's fuel. RaceMate assumes a full tank at an observed race start or the exit from a completely observed service visit with at least two stationary seconds. It combines your restricted tank capacity, at least three clean consumption samples and your pace to estimate a full-tank duration. It then subtracts that opponent's elapsed stint time and compares the remainder with its projected time to finish.

The calculation applies only to supported opponents in your class; your own row and other classes remain blank. Drive-throughs, towing, telemetry gaps, replays and unobserved starts cannot establish a refill. No separate caution-phase adjustment is applied. Different tank capacities, consumption, partial fills and fuel saving can make the forecast optimistic even within the same class.

## Pit exit estimate

Open **Settings → Pit stop estimate** to review pit lane loss and service times. To see the forecast alongside the cars you may rejoin, enable **Standings → Markings → Pit exit row**.

The pit exit model asks: **Where would your car rejoin if you boxed now?** It needs a race, your car on track and your car outside the pit lane.

You can display it as:

- **Pit exit (your car)** in any header or footer.
- The Fuel Calculator's **Pit exit** module, disabled by default.
- The Standings **Pit exit row**, disabled by default, with independently selected surrounding rows.
- A blue **PIT** ring on the Track Map.

The estimate reports class position, the car ahead at the predicted rejoin and total time lost. It assumes the field keeps its current pace and counts cars whose progress remains ahead after the loss. The rejoin point is where your car was that long ago on its own last clean lap (see the Relative's lap profiles in [Overlays](overlays.md)), so slow corners and fast straights fall where they are; before that lap exists, iRacing's estimates of cars in your class at their positions, else lap distance at your pace. With a clean lap available, the map position and the gap to the nearest class rival use the same time profile.

### Pit lane loss

Pit lane loss is the time a pit transit costs **compared with driving the bypassed section on track**. It is not the total time between pit entry and exit.

RaceMate learns from observed visits by any car, including drive-throughs. It subtracts stationary time and the SDK's reference time for the bypassed track section (`CarIdxEstTime`) from observed pit-road time. The median of recent valid visits is retained per track for future sessions.

Under **Settings → Pit stop estimate → Pit lane loss**, set a fixed value if needed. Clear that value to use the learned result. The interface shows the currently available evidence.

### Planned service

<p align="center">
  <img src="images/pit-stop-settings.png" alt="Settings for track-specific pit lane loss and car-specific service times" width="820">
</p>

Service is read from the current pit menu: requested fuel, tire flags and repairs. Fuel is capped at what fits in the tank. RaceMate uses the session's `DCRuleSet`. Default service runs fuel first. For [supported IMSA, NEC and DTM cars](https://support.iracing.com/support/solutions/articles/31000179080-series-specific-sporting-regulations-branding), fuel and tire work overlap.

| Display | Meaning |
| --- | --- |
| `+12 L · +0 s` | Twelve more litres fit without making the stop longer |
| `P5–P7 (±2 s)` | Your class position if the stop takes two seconds less or more |
| **OPEN · BY L17** | You can stop now and up to lap 17 |
| **BOX NOW** | This is the last possible lap |

**Extra litres** appear on the refuel card and as the header or footer metric **Extra litres during tire service**. RaceMate needs fuel and tires in the pit menu, no mandatory repairs and a measured or manually entered refuel rate. It never changes the menu.

> **Example.** At 3 L/s, a 20-second tire change leaves time for 60 L. With 48 L requested and room for 60 L in the tank, 12 L more fit in the same time.

**Tire times.** Two wheel guns service a pair at once, so one tire takes as long as two, and three as long as four.

| Built-in four-tire estimate | Time |
| --- | --- |
| GT3 | 20 s |
| GT3 under DTM rules | 7 s ([7.5 s for the 488 GT3 Evo, Ford GT GT3 and MP4-12C](https://support.iracing.com/support/solutions/articles/31000179517)) |
| GT4 | 35 s |
| TCR | 40 s |
| GTE, GT1 and LMP1 | 20 s |

These are the defaults encoded in this version, not a live lookup of simulator rules. For other cars or an override, enter **Service times**. Refueling is measured at your own stop or entered manually. Until a rate is known, RaceMate assumes **3 L/s**, or **1.5 L/s under NEC rules**. Times/rates are stored per car and rule set.

If tires are requested and their service time is missing, RaceMate leaves that time out, appends `?` to the loss and hides the position range. This warning stays visible even when estimate marks are off. Set the tire time under **Service times** to include the full stop.

## Limits to keep in view

- Forecasts assume observed pace continues; traffic, saving, weather and cautions can change it.
- Future stops by competitors are not automatically included.
- Late joining and interrupted telemetry limit pit counts, stint ages and inferred refills.
- Historical replay is not used as fresh live stint/fuel evidence.
- iRating change is an estimate for the current order, not a published result.

For unexpected blanks or abrupt changes, see [Troubleshooting](troubleshooting.md#fuel-and-strategy-values-are-missing).

---

← [Layouts and settings](layouts-and-settings.md) · [All guides](README.md) · [Track Map](track-map.md) →
