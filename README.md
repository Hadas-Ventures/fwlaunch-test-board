# Test board

A complete Zephyr app for a bare ESP32-C3 SuperMini that uses every part of the [fwlaunch SDK](https://github.com/Hadas-Ventures/fwlaunch-sdk). It also builds for an ESP32-C6, which connects [over Thread](#thread-on-an-esp32-c6) instead of Wi-Fi. Hadas Ventures uses it to test [fwlaunch.com](https://fwlaunch.com) end to end, and it is a working start for your own firmware. Its commands, flags and events are in [`definition.json`](definition.json).

| What | How |
|---|---|
| Flags | The blue light follows `led_pattern` (blink, breathe or off), `blink_period_ms` and `led_brightness_pct`. `temperature_offset_c` corrects the chip's thermometer |
| Experiments | Any flag. `rare_event_one_in` is the one to try: it changes how often the rare event comes |
| Events | `RareEvent`, with a chance of 1 in `rare_event_one_in` every 5 seconds. `Heartbeat` every minute, with uptime, free memory and temperature. `ButtonPressed` when you let go of BOOT |
| Commands | `Blink` (public) blinks the light. `SendRareEvent` sends the rare event now |
| Logs and crashes | Every `PW_LOG` line reaches the platform. `fw crash` on the console makes a crash report |
| Updates | Signed releases, in stages, with test devices first. MCUboot switches back if new firmware fails |

## The console

Open the board's USB serial port, for example with `west espressif monitor` or `picocom /dev/ttyACM0`. Every 5 seconds it prints the flags:

```
[00:01:05.012,000] <inf> board: flags: rare_event_one_in=20 blink_period_ms=1000 led_brightness_pct=30 led_pattern=blink temperature_offset_c=0.00
```

The value a board shows is the one it uses, also when an experiment chose it. The board does not know the variant's name: the portal does.

Type `fw` and Tab:

| Command | Does |
|---|---|
| `fw status` | Version, device ID, connection, network name and signal, temperature, and how many rare events so far |
| `fw wifi join "<name>" "<password>"` | Saves the Wi-Fi to join, and joins it. Leave out the password for an open network. The board remembers it across restarts and updates |
| `fw wifi` | The saved Wi-Fi and its signal |
| `fw wifi forget` | Leaves the Wi-Fi and forgets it |
| `fw thread join <dataset>` | On an ESP32-C6, in place of `fw wifi`. Saves the Thread network to join, and joins it |
| `fw thread` | The saved Thread network, its signal, and what the board can reach through it |
| `fw thread forget` | Leaves the Thread network and forgets it |
| `fw flags` | The flags now |
| `fw event` | Sends the rare event now |
| `fw blink [times]` | Blinks the light, 3 times unless you say |
| `fw crash [assert\|fault\|hang]` | Crashes on purpose. `assert` stops with a message, `fault` writes where there is no memory, and `hang` freezes until the watchdog restarts it. Each ends in a crash report with the logs before it |

## Get the code

It is laid out like any product's firmware: `app/` is the firmware, and `manifest/west.yml`
fetches the rest into `third_party/`: Zephyr, and the product's code from fwlaunch.com, which
brings the [fwlaunch SDK](https://github.com/Hadas-Ventures/fwlaunch-sdk) at the version that code
was made for.

The product's code is a private git repository on fwlaunch.com. Git signs in with an API key of
the product that may read the SDK: make one under **CI access**, and keep it in a file outside
any repository, named after the product: `~/fwlaunch-keys/sdk-<product ID>`. Then tell git to
look there, once:

```sh
git config --global credential.https://api.fwlaunch.com.useHttpPath true
git config --global credential.https://api.fwlaunch.com.helper '!f() { [ "$1" = get ] || exit 0;
  id=$(sed -n "s|^path=git/\(.*\)\.git.*|\1|p"); k=~/fwlaunch-keys/sdk-$id;
  [ -f "$k" ] || k=~/fwlaunch-keys/sdk; echo username=key; echo "password=$(cat "$k")"; }; f'
```

Git then answers each product's repository with that product's key, and any other with
`~/fwlaunch-keys/sdk`.

Then, with [west](https://docs.zephyrproject.org/latest/develop/west/install.html) and the
[Zephyr SDK](https://docs.zephyrproject.org/latest/develop/toolchains/zephyr_sdk.html) installed:

```sh
git clone https://github.com/Hadas-Ventures/fwlaunch-test-board
cd fwlaunch-test-board
west init -l manifest
west update
west blobs fetch hal_espressif
pip install -r third_party/zephyr/scripts/requirements.txt
```

The manifest names Hadas Ventures' own product, so `west update` needs one of its keys. For
yours, see below.

## Make it yours

1. At [app.fwlaunch.com](https://app.fwlaunch.com), make a product and paste `definition.json`
   as its service definition, or describe your own. Turn on flags, analytics, experiments and
   crash reports.
2. In `manifest/west.yml`, change the `test_board-fwlaunch` project to the address and version
   on your product's **SDK** page, then run `west update`. If you changed the definition, change
   `app/src/main.cc` to match: the generated header's names follow the product's package.
3. Each change to the product makes a new version of its repository: v2, v3 and so on. Move
   `revision` forward when you want it. Builds in CI should fetch from a copy you keep, not from
   fwlaunch.com every time.
4. Make a release key: `west fwlaunch keygen --out release.pem`.
   Add `release.pub.pem` under the product's signing keys, and keep `release.pem` private and
   backed up.

## Build

```sh
west build -b esp32c3_supermini --sysbuild -d build/1.0.0 app
west build -b esp32c3_supermini --sysbuild -d build/1.1.0 app -- -DCONFIG_MCUBOOT_IMGTOOL_SIGN_VERSION='"1.1.0"'
```

The version comes from `app/VERSION`, or from the setting as in the second line. The light
blinks as many times as the middle number of the version when it starts, so 1.1.0 blinks once
and 1.2.0 twice.

## Set up a board

A board needs its own identity before it can connect: a private key that only it has, and a
certificate for that key from fwlaunch.com. The release tool does what a factory station does,
for one board after another. For each serial port it makes the board's key, gets its certificate
with a factory API key, writes the factory data in the SDK's layout
([`fwlaunch_zephyr/factory.h`](https://github.com/Hadas-Ventures/fwlaunch-sdk/blob/main/ports/zephyr/public/fwlaunch_zephyr/factory.h)),
and flashes the board with MCUboot and the firmware. That erases the board first.

Make a factory key under **CI access** ("Request device certificates"), with as many
certificates as boards, and put it in `.env`, which git ignores:

```sh
# .env
FWLAUNCH_DEVICE_CERTIFICATE_KEY=fwlaunch_...
```

Then, in the Zephyr environment, which has esptool:

```sh
west fwlaunch factory /dev/ttyACM0 /dev/ttyACM1 -d build/1.0.0 \
  --revision B --brand-key release.pub.pem
```

`west fwlaunch` reads `.env`, takes the product's ID from its repository, and finds the firmware
in the build folder: `build/` unless `-d` names another. `west fwlaunch help` lists the rest.

It prints each board's device ID. Mark one as a test device in the portal, so it gets new
releases first. Then open each board's console and give it your Wi-Fi:

```
fw wifi join "My network" "my password"
```

The firmware trusts the public certificate authorities in [`app/src/roots.cc`](app/src/roots.cc): those of fwlaunch.com and of Google Cloud Storage, where firmware is downloaded from. A board whose factory data names its own authority uses that instead.

## Thread on an ESP32-C6

It runs on ESP32-C6 SuperMini boards, through the Thread border router of a Google Nest. After you
update `manifest/west.yml`, run `west update`, which fetches OpenThread. Then:

```sh
west build -b esp32c6_devkitc/esp32c6/hpcore --sysbuild -d build/c6-1.0.0 app
```

The same build is for a DevKitC and for the small SuperMini boards.

It is the same product, with `esp32c6` as another kind of hardware. Set a board up as above, with
`-d build/c6-1.0.0`. The console is the chip's own USB: on a DevKitC, the socket marked USB.

**What the home needs:** a Thread border router with NAT64, because Thread has only IPv6 and
fwlaunch.com has only IPv4. Border routers with Thread 1.4 must have it. `fw thread` says whether
yours does:

```
My home, child, -54 dBm
IPv4 servers through NAT64: yes. IPv6 to the internet: no. DNS in the border router: yes.
```

**The dataset** is the network's name, channel and key, in hex. Anyone who has it can join the
network, so treat it as a password. The OpenThread Border Router prints it with
`ot-ctl dataset active -x`. For a network made by a Google border router, Home Assistant's Android
app can copy it from the phone, under **Settings > Connectivity > Thread** in Home Assistant.

**The board's model** matters for these, all in `app/boards/esp32c6_*`:

| Part | Now |
|---|---|
| Flash | Laid out for 4 MB, which also works with more. An update cannot change the layout, so choose before you make many boards |
| Button | GPIO 9, which is BOOT on a DevKitC |
| Light | The plain light on GPIO 15 of an ESP32-C6 SuperMini. A DevKitC has only a colour light, which needs another driver |
| Radio power | 10 dBm |

## Release a version

```sh
west fwlaunch pack -d build/1.1.0 --sign-with release.pem --out test-board-1.1.0.fwlaunch
# Or the ESP32-C3's and the ESP32-C6's builds of one version, in one bundle:
west fwlaunch pack -d build/1.1.0 -d build/c6-1.1.0 --sign-with release.pem --out test-board-1.1.0.fwlaunch
# With FWLAUNCH_DEVELOPER_UPLOAD_KEY in .env: an upload key.
west fwlaunch upload test-board-1.1.0.fwlaunch --notes "What changed"
```

Signing happens on your computer: the private key never leaves it. The platform checks the bundle, and no board gets it yet. Releasing takes two approvals in the portal:

1. **Start on test devices.** The boards marked as test devices get it. A key or GitHub repository can do this step by itself, if it was set up to.
2. **Approve the rollout**, once the test devices are running it. It then goes out to the other boards in stages, and pauses by itself if boards crash. Only a person can do this.

## How it uses the SDK

- **`manifest/west.yml`** brings the SDK and the product's code as Zephyr modules. **`app/CMakeLists.txt`** links `test_board_sdk`, the library made from the definition, and **`app/prj.conf`** turns the SDK on with `CONFIG_FWLAUNCH=y`.
- **`app/src/main.cc`** reads the board's identity with `fwlaunch::zephyr::ReadFactory()`, calls `fwlaunch::zephyr::Init()` with it, registers the command service, and calls `fwlaunch::Start()`. Flags are read with `fwlaunch::flags::Use()`, which also tells the platform that an experiment's value was really used. Events go out with `fwlaunch::events::Log()`.
- **Logs:** `PW_LOG_INFO` lines are tokenized by Pigweed and sent to the platform, which turns them back into text. Zephyr's `LOG_INF` lines are for the console.
- **`app/src/shell.cc`** adds the `fw` commands to Zephyr's shell.
- **`app/src/wifi.cc` or `thread.cc`** joins the saved network. **`network.cc`, `watchdog.cc` and `light.cc`** keep the time, restart a frozen board, and drive the light.

## License

Apache 2.0: see [LICENSE](LICENSE).
