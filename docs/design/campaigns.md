# GT Mode campaigns

A campaign gives a GT Mode career its own event list, progression, dealer stock and saves.
You can keep playing the original career and install as many campaigns as you like. Each
campaign chooses which disc events to include. A reference to the Sunday Cup can be just
one small text file, even if you change the distance of one race.

## Play a campaign

1. Open the required GT4 disc. Install the campaign ZIP and any required packs in
   [Mods](../PLAYING.md#mods). Enable them for that disc. Open a mod's details to see
   the campaigns it contains and their requirements.
2. Open **Saved games → New game**. Select the campaign to check its description, version,
   disc and dependencies, then choose **Start new game**. Choose **Original GT Mode** for the
   regular career. With no campaigns installed you can start the original game directly.
3. Use **Saved games** to switch back or start another slot. **Play** and the next startup
   use the last selected career for that disc.

RetroAchievements is off for the whole campaign, including tests and resumed races.
This applies even to an unmodified copy of a disc event. You can still earn achievements
in **Original GT Mode** with the campaign installed.

The campaign applies to that GT Mode career. Ordinary event mods appear there only when the
campaign includes them. Installing a car pack makes its cars available to the author. The
campaign still chooses which cars the player can buy. Prologue uses its own School Mode.

## Make a campaign

Open **Campaign creator** from the hub, or use `--screen campaigncreator` with a GT4 disc.
The first time, the creator opens **New campaign**. If you already have campaigns,
choose **New campaign** or select a campaign to edit it in place.

| Starting point | Initial contents |
| --- | --- |
| **Current disc** | Links to the disc's events, one-make races and dealer lists. Uses the disc's progression, prizes, starting conditions and weekly stock. |
| **Empty campaign** | No events, dealers, used cars, missions or licenses. Players start with an empty garage and the disc's opening credits. |
| **Another campaign** | Links to the selected campaign's events, dealers and progression. Players need both campaigns installed. |

Enter a name and check the **Campaign ID**. This permanent ID identifies the mod and
its saves. Choose **Create and edit campaign** to create the mod and open the editor.
The editor saves changes as you work, even if the campaign isn't playable yet.
**Undo last change** restores the previous files during this editing session.

![Campaign editor with Events selected above Dealers and Progression. The right panel shows the event and race counts by hall.](campaigns/editor.png)

### Edit a race

1. Open **Events → Beginner Events → Sunday Cup** on a US disc. Select **Race 1**
   under **Race length and prize money**. Edit **Laps** or a finishing position's payout.
   Timed races show **Time limit** in minutes instead of a lap count.
   On wide screens the track and original disc settings appear beside the controls.
2. Return to Sunday Cup. **Review and reset changes** lists the settings you've
   changed. Select one to restore its original value. Use **Edit this event** for car
   rules, opponents or track changes, then choose **Save and return**.
3. To add a race to the hall, choose **Add existing event** for an event from the
   disc, a mod or this campaign. **Create new event** opens Event creator.
   **Edit shared event** changes every use of a custom event in the campaign.
   **Edit this event** changes only the selected entry.

Moving an event preserves its results. **Duplicate event** gives the copy its own
results and prizes. Removing an entry leaves the original event available.

### Expand a disc event

Open **Sunday Cup → Edit this event**. Choose **Add a race**, select **Course** and
pick a track from the disc or an enabled pack. New races start with the first disc
race's rules and opponents. You can change the distance, lineup and other settings.
Open any race to move it up or down or remove it. Keep at least one race.

Use **Format** to switch between single races and a championship. A championship
uses one lineup for the whole series. Check **Opponents** and **Prizes** after
switching. Choose **Save and return** to apply the changes to this campaign.
**Review and reset changes → Reset all event settings** restores the disc races
and format. Moving a race keeps its results and payouts. Removing a race and
adding another on the same track gives the new race its own results.

The campaign records the track packs it needs. Players install those packs and
start a separate career. The new rounds count toward winning the campaign event.
Original GT Mode and its achievements are unchanged.

### Set race rules for every event

Open **Events**. The **All races** rows at the top apply to every race in the campaign.
**Event's own** keeps each event's value.

| Row | Choices | What the race gets |
| --- | --- | --- |
| **Opponents** | 1–31 | Sets the number of opponents for single races and championships. Solo races stay solo. |
| **Starting place** | Pole, 2nd … 32nd | Your place on the grid. Later championship rounds still line up by the standings. |
| **Laps** | 2x–8x | The event's laps multiplied, up to 99. Timed races and the Endurance hall keep their length. |
| **Tire wear** | 1x, 2x, 4x | Tire wear on, at that rate. |
| **Fuel usage** | 1x, 2x, 4x | Fuel use on, at that rate, in races on courses that count fuel. |

A race's own change in **Edit this event**, or its **Laps**, comes first. Each race page lists
the **All races** settings it takes. With every row on **Event's own**, the events run exactly
as their sources do.

### Set prizes

- Open **Events → Beginner Events → Sunday Cup → Prizes** for the event's payouts
  and prize car. **Save and return** takes you back to Sunday Cup. Use **Extra prize
  requirements** to add conditions to the event win and **Prize car frequency**
  to control repeat wins.
  **Edit this event → Prizes** opens the same settings in the full event editor.
- For an additional car, use **… → Add bonus car** beside **Prizes** or press Square
  on that row. A **Bonus car** has its own requirements and frequency. The winner
  receives it alongside the regular prize. A draw among several prize cars awards
  just one of those cars.
- Open **Progression → Milestone rewards** for license, driving mission and completion
  rewards. Select a goal to change or remove its car. A reward marked **Off** depends
  on an activity or rule the campaign has disabled.
- Choose **Add milestone reward**, select a car and set **Requirements**. You can combine
  goals, such as winning a hall's events and earning a license. This adds a separate
  reward and leaves each event's own prize in place. If the only requirement is
  winning one event, the reward appears as a **Bonus car** on that event. Add a
  second condition and the reward appears under **Milestone rewards**.

![Progression with Milestone rewards selected below Licenses and Driving missions. The right panel directs race payouts and prize cars to Events.](campaigns/progression.png)

### Set up the rest of GT Mode

- **Dealers** controls the new, legendary and complete car lists, prices, purchase
  requirements and weekly used cars. For an empty start, make at least one car
  affordable and available.
- **Progression** sets opening credits, starting garage, earlier save transfers,
  license and mission availability, milestone rewards, completion goals and ending conditions.
- **Campaign details** edits the version, description and requirements.
  **Review changes** compares the campaign with the disc.
- **Check campaign** lists errors and warnings. Fix errors before testing or
  exporting. A warning can flag an unaffordable first car or a required car that
  can only be won in the race that requires it.
- **Test campaign** starts a temporary career. Exit GT Mode to return to the editor.
  **Export ZIP** packages the campaign for installation through Mods. The ZIP
  includes referenced custom events, local artwork and liveries supplied by the
  campaign's own mod. Players install other required packs separately.
  Disc data, personal saves and test saves stay out of the ZIP.

## Files and identity

The creator writes this layout under the app's mods directory. A mod can also contain more
than one campaign. Files are UTF-8 INI documents. Use a separate line for each key and
comma-separated lists. Lines beginning with `;` or `#` are comments.

```text
mods/club.grassroots/
  mod.ini
  campaigns/club.grassroots/
    campaign.ini
    progression.ini
    events/opener.ini
    events/final.ini
    definitions/tour.ini
    dealers/starter.ini
    used/0.ini
    pictures/
```

The top-level `mod.ini` is a normal mod manifest. The creator generates it automatically.
Keep private events under the campaign's `definitions/` directory. A top-level
`mods/<pack>/events/` directory adds ordinary events to the original career.

```ini
[campaign]
format = 1
id = club.grassroots
name = Grassroots Racing
author = Club Racing
description = Buy a Civic at Honda in Japan. Win the Sunday Cup to unlock Track Tour.
version = 1.0
save_version = 1
discs = SCUS-97328
```

- Use a unique ID of 1–96 lowercase ASCII letters, digits, underscores, hyphens or dots.
  Avoid a leading or trailing dot and consecutive dots. Apply these rules to campaign,
  event, round, dealer, definition and custom reward IDs. Release names, translations,
  display order and filenames can change. Keep IDs stable and retire old IDs permanently
  when removing content.
- `discs` accepts a list of exact keys, optionally qualified by revision. `SCUS-97328`
  accepts both US retail revisions. `SCUS-97328@1.01` limits it to that revision. The
  Online Public Test uses `SCUS-97436`. **Spec II uses `SCUS-97436-SPEC-II`** even though
  both discs share a serial. The ordinary mod's own compatibility rules still apply.
  Test each listed disc. Its catalog must contain every referenced item.
- `requires_mods` lists enabled pack IDs for events, cars, makers or courses.
  `requires_campaigns` lists parent campaign IDs. `requires_liveries` lists mandatory
  `mod/folder` IDs. These fields are optional. Missing required content, two active
  campaigns with the same ID, or a dependency loop blocks play.
- `version` identifies the release. `save_version` is a positive integer for save
  compatibility. Leave it alone for compatible changes. See [Updating a career](#updating-a-career).

## Worked example

The following files together make a small US retail campaign using the manifest above.
Leave `used/` and `pictures/` empty for this example. A player can buy one inexpensive car,
win the Sunday Cup, then enter a two-round championship.

### Opening conditions

`progression.ini` sets a custom opening balance. Every event is required by default.
With these settings the ending comes after the required races and championship title.

```ini
[progression]
preset = open
starting_credits = 5200
garage = empty
licenses = none
missions = none
used = none
```

### An affordable starter

`dealers/starter.ini` supplies the Honda new-car counter in Japan. Only the Civic is available
at first. A 1,600-credit purchase leaves 3,600 credits. The CR-X goes on sale after the cup.

```ini
[dealer]
id = starter
maker = honda
page = new
source = none
cars = civic_sir2_92, crx_sir_90

[offer:civic_sir2_92]
price = 1600

[offer:crx_sir_90]
price = 2500
requires_win = opener
```

### A disc event with an override

`events/opener.ini` changes just the first race's lap count. The ticket still gets its
other races, entry rules, opponents, artwork, translations and prize from the disc.

```ini
[event]
id = opener
source = disc:am_sunday_0000
hall = beginner
order = 10

[race:am_sunday_0001]
laps = 1
```

### A private championship

`events/final.ini` places a new ticket in the Beginner Hall. The unlock names the
campaign's `opener` ID.

```ini
[event]
id = final
source = local:tour
hall = beginner
order = 20
requires_win = opener
```

`definitions/tour.ini` uses the [Event creator format](../PLAYING.md#mods). Both races
share the same three opponents. Each round has a permanent ID. Winning both and the title
pays 9,000 credits and awards a car.

```ini
[event]
title = Track Tour
description = Two short races for the club championship.
championship = yes
prizes = 2000, 1000
bonus = 5000
prize_cars = a112_abarth_79:0

[field]
opponents = civic_sir2_92:1, civic_sir2_92:0, civic_sir2_92:2

[race1]
id = east
course = tsukuba
laps = 1
cars = 3
grid = listed

[race2]
id = west
course = mini
laps = 2
cars = 3
```

With no other purchases and a first-place finish in every race, the US retail game
ends this example at 100% with 15,600 credits and three cars. Five Sunday Cup races
pay 600 credits each. The Track Tour pays 2,000 per round and a 5,000-credit bonus.
Each ticket awards one car.

## Race settings

`progression.ini` can hold a `[races]` section. Its values apply to every round of every
event in the campaign. A round's own value in its placement, such as `[race:west] cars = 3`,
comes first. Each key accepts `default` to keep each event's own value, which also drops a
value inherited through `[progression] source`.

```ini
[races]
cars = 15
place = 1
laps_scale = 2x
tire_wear_scale = 2x
fuel_usage_scale = 2x
```

| Key | Values | Effect |
| --- | --- | --- |
| `cars` | 1–31 | Sets the number of opponents for single races and championships. Rounds with no opponents stay solo. |
| `place` | 1–32 | Your starting place, `1` pole. Later championship rounds line up by the standings. |
| `laps_scale` | `1x`–`8x` | Multiplies a lap race's laps, up to 99. Timed races and the `endurance` hall keep theirs. |
| `tire_wear_scale` | `1x`, `2x`, `4x` | Turns tire wear on at that rate. Replaces a round's `tire_wear = off`. |
| `fuel_usage_scale` | `1x`, `2x`, `4x` | Turns fuel use on at that rate where the course counts fuel. |

A placement can set the same per-round keys: `cars`, `place`, `laps`, `tire_wear_scale` and
`fuel_usage_scale`. A round's explicit `laps`, `time_limit` or `tire_wear` keeps the campaign's
length or wear scale off that round. Events with settings to apply get their own race rows in
memory, as an edited placement does. Results stay with the ticket and round IDs.

## Event references

Each `events/*.ini` places one ticket. Removing the file removes the ticket. Referenced
content is read when the campaign is resolved. Unchanged disc entries use the original
race rows. For an edited entry the game builds temporary rows in memory, applying only
the specified changes. No disc data is written back.

| `source` | What it reads |
| --- | --- |
| `disc:am_sunday_0000` | The complete disc event. Use **Current disc** to get IDs for the current region. |
| `local:tour` | `definitions/tour.ini` in this campaign. |
| `mod:club/tour` | `events/tour.ini` from the enabled mod `club`. Declare `club` in `requires_mods`. |
| `campaign:series.one/final` | The already resolved `final` ticket from `series.one`, including its overrides. Declare the parent in `requires_campaigns`. |

`hall` accepts `beginner`, `professional`, `extreme`, `japanese`, `american`, `european`,
`endurance`, `rally` or `dealer:<maker>` for a one-make page. Lower `order` values come
first, with the ID breaking ties. The template spaces entries ten apart.

- A placement inherits omitted fields. Set a numeric value to `0` where the field allows
  zero, a flag to `no` or a list to empty to override it. To remove the prize car use
  `prize_cars = none`. Delete an override to restore the source. A second placement with
  a new ID can use the same source independently.
- Put changes to names, descriptions, localized text, artwork, payouts and prize cars
  in `[event]`. Use `[entry]` for regulations, `[field]` for a shared opponent pool and
  `[tune:name]` for a tuned opponent. An edited lineup replaces its source lineup. A
  championship uses one shared field. Use the Event creator for the available settings.
- For a disc event, `rounds` in `[event]` lists the round IDs in order. Omit it
  to keep the disc order. Use the disc race code to keep an existing race. Give
  each new race a unique ID and set its `course` in `[race:<id>]`. For example,
  `rounds = am_sunday_0002, am_sunday_0001, east` keeps just the second and first
  races in that order and adds `[race:east]`. Use `championship = yes` or `no`
  to change the format. These changes apply only to this ticket.
- A private campaign event can have 1 to 99 rounds. Number the sections `[race1]`,
  `[race2]` and so on. Give each round a permanent `id`. Without one the default is `round1`,
  `round2` and so on. A placement changes a round by `[race:<round_id>]`, for example
  `[race:west]`. Change the private definition to add or remove rounds, switch between
  single events and championships, or change the base race.
- A round can override its course, `laps` (1–99) or `time_limit` in minutes, field size,
  lineup, start, grid, driver settings and payouts. `cars` counts opponents. The maximum
  is 31 in a championship or a single race. GT Mode uses full courses.
  `prizes` lists up to six places. Write payouts and championship `bonus` in whole hundreds
  of credits. Per-round payouts take precedence over the ticket's defaults.
- Put [offline rules](../PLAYING.md#mods) on the source event's numbered rounds. For example,
  `[race2.car2]` with `ballast_kg = 25` adds 25 kg to the first opponent for round two.
  Rules belong to that round, including after resuming a championship. A listed grid can
  use `place = 2` to start the player second. Later championship grids follow the standings.
  Use `game = gt4` in `[event]` for GT4-only definitions.
- A disc reference keeps the original ticket and banner. New events get a ticket and
  banner with the campaign and event names. Generated art takes no space in the ZIP.
  To replace the banner or ticket, set `picture` or `icon` to a relative PNG path.
  Keep each dimension at or below 2,048 pixels. The Event creator can prepare the images.

## Opponent liveries

Enable the livery mod. In Event creator, open **Opponents**. A championship has one
lineup. If the races have their own opponents, choose the race you want to edit.
You can also open a race and choose **Race opponents**. Select a car, then **Color / livery**.
The picker lists every factory paint, including those the dealer keeps back, followed by
installed liveries. After choosing a design, check the rotating car
beside the opponent settings. The panel shows the livery ID and its fallback paint.
**Random at race start** keeps the usual random choice.

For a team edition of Grassroots Racing, create a campaign named **Grassroots Racing -
Team Colors** with ID `club.colors`. Choose **Another campaign** and select Grassroots
Racing. The new career references the original two tickets, starter inventory and
progression. Its saves are independent. The only change needed to the championship
is the `[liveries]` section in the new campaign's `events/final.ini`.

```ini
[event]
id = final
source = campaign:club.grassroots/final

[liveries]
field.1 = civic_sir2_92, club.colors/red
field.2 = civic_sir2_92, club.colors/blue
```

The number after the dot is the **one-based position in the opponent list**. The
number after the colon in `opponents` is the **zero-based factory paint** used as
a fallback. A round-specific pool uses `race1.1` in a definition or ordinary event,
and `race:west.1` in a placement. The car label must match the actual car, including
when the opponent is a tune or a disc opponent.

To try this with two [custom colors](../PLAYING.md#mods), use the following file at
`mods/club.colors/liveries/red/livery.ini`. For `blue/livery.ini`, use `name = Club Blue`,
`finish = 0` and `color = #1265DA`. The third Civic keeps its factory paint.

```ini
[livery]
name = Club Red
author = Club Racing
model = civic_sir2_92
finish = 1
color = #EE342D
```

The ID combines the installed pack and livery directory. A computed color stored
as a single file can use its filename. The chosen design stays the same when players
reorder their packs. Removing an optional livery leaves the reference in the event
and uses the recorded factory paint. Reinstall it to restore the design.
For a mandatory design add `requires_liveries = club.colors/red` to `[campaign]`.

**Export ZIP** includes the campaign's own referenced colors and liveries. Put them
in `liveries/` beside `mod.ini` in the mod with the campaign's ID. The creator packages
the definition and the matching texture PNGs for each selected or required design.
It leaves unrelated files and unused designs out. References to other packs stay
as references. Players install those packs and the parent campaign separately.

## Progression and rewards

`preset = disc` uses the disc rules and opening garage. `preset = open` starts with
unlocked halls and an empty garage. `garage = disc` or `garage = empty` overrides this
choice. `starting_credits` takes effect once at new game creation. Omit it or use
`disc` to keep the disc balance. A child can inherit settings with
`source = campaign:series.one` in `[progression]`.

| Setting | Values |
| --- | --- |
| `transfer` | `disc` allows the disc's transfers from GT3 and Prologue. `none` disables them. Defaults to `disc` for the disc preset and `none` for the open preset. |
| `licenses` | `disc`, `none` or a list such as `b, a, ib, ia, s, coffee` using available categories. |
| `missions` | `disc`, `none`, numbers or ranges such as `1-4, 8`. |
| `required_licenses`, `required_missions` | `all`, `none` or a subset of the available list. By default the selected missions count, licenses do not. |
| `world` | The ID of the event used as the World Championship in the disc rules. |
| `ending` | `yes` or `no`. The disc preset uses the World Championship when present. Otherwise the default finish is full completion. |
| `used` | `disc` or `none` for weeks without a schedule override. |

On discs with game data transfer, **Home → Status** can import credits once when
transfers are enabled. Because a license transfer can grant both B and A, both
categories must be available and unlocked before a player can import licenses.

Every required race win counts once. A championship adds one goal for its title.
Each required license category and mission adds one goal. Set `optional = yes` on a
ticket to exclude it from the completion denominator. It can still unlock things.

### Unlock conditions

The same fields work on `[event]`, `[prize]`, `[dealer]` and individual offers. In
`progression.ini` use `[hall:extreme]`, `[license:ib]`, `[mission:8]`, `[world]`,
`[ending]` or a `[reward:<id>]` section. An event must satisfy both its hall and
ticket requirements. Entry regulations, such as drivetrain restrictions, still apply.

```ini
[hall:extreme]
require = any
requires_win = final
requires_license = ib

[reward:first_car]
car = a112_abarth_79
paint = 0
requires_hall = beginner:2
repeat = no
```

- `require = all` is the default. `any` accepts one condition. `none` clears an inherited
  condition. Supplying a new condition replaces the source expression as a whole.
- `requires_win` takes event IDs. `requires_hall` takes `hall:count` pairs. A series
  counts as one event win. `requires_license` takes license IDs, `requires_mission`
  takes mission numbers and `requires_completion` takes a percentage such as `25` or
  `12.5`. Separate multiple values with commas.
- Under the retail preset, Extreme Hall needs the World Championship and Endurance
  needs 25% completion. Spec II uses International B and 20% respectively. Removing a
  prerequisite can leave a hall unreachable. Change the gate, choose a different
  World Championship or remove its dependent events. **Check campaign** follows
  alternative unlock paths and reports missing targets and unreachable requirements.
- On retail GT4, the disc preset requires wins in all other mandatory Beginner and
  Professional events before the World Championship. Spec II requires no prior event
  wins. International B opens Extreme Hall and A-spec racing in the championship
  requires International A. On either release, use `[world]` to set championship
  requirements. An explicit requirement on the ticket takes priority. Use `[ending]`
  for a different finish condition.
- A ticket's prize follows the event win and any `[prize]` conditions. `repeat = yes`
  or `no` in `[event]` overrides the original frequency. A custom `[reward:<id>]`
  needs a car and at least one condition. `paint = -1` chooses a random factory color.
  Use `remove = yes` to suppress an inherited custom reward.
- **Milestone rewards** writes changes to disc milestones under `[awards]`, keyed by
  the disc's award IDs. A car label replaces the award and `none` disables it.
  The editor also reads existing `win.<event>.car` entries here. Each event that
  uses the disc prize inherits that change. A `prize_car` or `prize_cars` setting
  on the event takes precedence, including `prize_cars = none`. To restore the
  disc car on one event, select **Review and reset changes → Restore disc prize**.

## Dealer stock

One `dealers/*.ini` file supplies one `maker` and `page` pair. Valid pages are `new`,
`legendary` and `complete`. The counter's `id` is the target for parent references.
An omitted page offers nothing.

```ini
[dealer]
id = classic
maker = alfaromeo
page = legendary
source = disc:alfaromeo.legendary
requires_win = opener
```

Use `source = none` for a new list, `disc:<maker>.<page>` for a disc list or
`campaign:<campaign_id>/<dealer_id>` for a parent list. `cars` replaces the entire list,
including when empty. Use `remove` and `add` to subtract or append labels. An
`[offer:<car_label>]` section can set a price and conditions. Set `price = disc` to
restore the standard price. A car can appear at several counters. Removing it from
stock leaves the model available for opponents, prizes and existing garages.

### Weekly used cars

The editor shows weeks 1–100. The files run from `used/0.ini` to `used/99.ini`.
A week can inherit the disc, inherit a parent override, or start empty. Keep the offer
number stable so the game knows which cars have sold, even when an earlier offer is
hidden. This example replaces the first week.

```ini
[week]
source = none

[offer:0]
lot = 1
car = civic_sir2_92
paint = 0
mileage = 42500
price = 2400
```

- `[week] source` accepts `disc`, `parent` or `none`. Inherited slots can override
  individual fields, apply unlocks or use `remove = yes`.
- `[offer:0]` through `[offer:255]` use the save's weekly sold flags. A new offer
  requires `lot`, `car` and `price`. Lots 0, 1 and 2 are the early cars and the first
  and second halves of the nineties. The lists hold 80, 80 and 96 cars respectively.
- `mileage` is in kilometers, from 0 to 100,000. Use `disc` for the normal mileage
  or price. A sold car stays sold after reload. The next week has its own stock.

## Updating a career

A campaign stores its slots under `<save folder>/campaigns/<disc key>/<campaign id>/`.
Original saves retain their usual paths. Each campaign slot includes the game, garage
and a `.campaign` companion with identity, compatibility, results, claims and extra
championship state. Back up and restore the **whole slot** together. The save-folder
move includes campaigns. To edit a slot, enable its campaign and required packs, then
choose **Saved games → Edit** at the hub or open the [Save editor](../SAVE_EDITOR.md).
PS2 card export and cross-career trading are unavailable for campaign saves.

- Compatible updates keep wins by ticket and round ID and keep claimed rewards by ID.
  A removed record remains dormant. Reusing its ID brings that old history back.
- Finish an in-progress championship or suspended race before updating the campaign.
  These also check the resolved content. A suspended race belongs to its exact slot.
- If a campaign disappears, its saves remain listed. Reinstall or re-enable the
  required version, disc and packs. If the author changes `save_version`, return to
  the compatible release for the old slots. There is no automatic migration across
  incompatible versions.
- An interrupted write can leave a `.pending` generation for recovery. Leave it with
  the other files. If the game, garage and companion cannot be matched, loading stops
  so that the slot can be restored from a complete backup.

## Implementation and checks

[Catalog](../../src/gt4r/campaign/catalog.cpp) reads the clean disc. The
[resolver](../../src/gt4r/campaign/resolve.cpp) checks dependencies, references and
[progression](../../src/gt4r/campaign/progress.cpp). The [session](../../src/gt4r/app/campaign_session.cpp)
passes the same resolved campaign to the menus and the race database. [Event overlays](../../src/gt4r/formats/db/mod_events.cpp)
supply runtime rows. [Menu lists](../../src/gt4r/menu/campaign_menus.cpp),
[prizes](../../src/gt4r/menu/campaign_presents.cpp) and [dealers](../../src/gt4r/menu/campaign_dealers.cpp)
apply it to GT Mode. [Save libraries](../../src/gt4r/campaign/library.cpp) and
[generation recovery](../../src/gt4r/save/campaign_files.cpp) keep careers separate.

Run the [test suites](../BUILDING.md#tests) with and without a disc. For a focused run,
select `campaign`, `mod_event_opponent_livery` and `mod_event_creator_files`. The
[career tests](../../tests/test_campaigns.cpp) compare original and generated templates,
install ZIPs, exercise dealer purchases and weekly rollover, check compatible changes,
and run championship results through the game's menus. For each supported disc, check
the untouched opening, hall requirements, rewards and weekly stock. On Spec II also
check randomizers, discounts, race length and custom regulations. For a visual check,
run Preview and a race with two liveries for one model and a factory-painted control.
