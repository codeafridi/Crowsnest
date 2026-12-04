<div align="center">

<img src="site/logo.svg" width="104" height="104" alt="Crowsnest" />

# Crowsnest

### A local first HUD that follows the app you are using, and a console with 35 views for everything the machine does.

[![latest release](https://img.shields.io/github/v/release/codeafridi/Crowsnest)](https://github.com/codeafridi/Crowsnest/releases)
[![license](https://img.shields.io/github/license/codeafridi/Crowsnest)](LICENSE)
[![top language](https://img.shields.io/github/languages/top/codeafridi/Crowsnest)](cpp)
[![stars](https://img.shields.io/github/stars/codeafridi/Crowsnest)](https://github.com/codeafridi/Crowsnest/stargazers)

<code>curl https://raw.githubusercontent.com/codeafridi/Crowsnest/main/install.sh | sh</code>

[Quickstart](#quickstart) · [Capabilities](#capabilities) · [Tour](#tour) · [Platforms](#platforms) · [Configuration](#configuration) · [FAQ](#faq) · [Documentation](#documentation)

<img src="docs/shots/console.webp" alt="Crowsnest console on the Overview page, showing host and focused app charts with event ticks" width="1000" />

</div>

## New features to be added

Planned, not shipped yet:

- A read-only web view for the LAN, off by default and token-guarded, so you can check the box from a phone.
- Custom metric tiles on MY BOARD: pin any DogStatsD metric next to host values.
- A CPU sparkline on the strip that opens the 24-hour rewind.
- Alert presets for ntfy, Telegram and Slack, with a test send.
- One-command installs through Homebrew, Scoop and winget.
- Signed and notarized macOS and Windows builds.
- Managed relay hosting with a 14-day trial (needs a domain, a server and SMTP).

> [!NOTE]
> Crowsnest reads the machine it runs on. No account, no cloud dependency, no
> telemetry service. The only traffic is what you switch on and can name.

`top` answers "how busy is this box". Crowsnest answers "what is the app I am
using doing, and why did it get slow". It follows the focused window and shows
that app's cost in a strip that stays on top, then opens into a full console:
host, kernel, containers, Kubernetes, logs, traces, cost, cloud and a timeline
that ties a spike to the event that caused it.

The desktop app is free and complete on its own. Shared state across machines
lives in the Crowsnest relay, a separate server that nothing talks to until you
enable it. The relay is MIT and free to run yourself; the managed relay is the
paid option.

## Quickstart

Linux and macOS, in a terminal:

```sh
curl https://raw.githubusercontent.com/codeafridi/Crowsnest/main/install.sh | sh
```

Windows, in PowerShell:

```powershell
irm https://raw.githubusercontent.com/codeafridi/Crowsnest/main/cpp/packaging/windows/install.ps1 | iex
```

The script detects the platform **and the Linux architecture** (x86-64 or
arm64), installs the matching self-contained build and puts `crowsnest` on your
path. Every release also carries `.deb` packages and AppImages for both
architectures, a `.dmg`, an `.msi` and a portable zip for people who prefer to
install by hand. 32-bit ARM is refused with a clear message.

The first start puts a compact strip on screen. Click it to open the console.

```sh
crowsnest run        start in the foreground
crowsnest start      start in the background
crowsnest status     version, uptime, running instances
crowsnest logs       tail the log
crowsnest update     install the latest release
crowsnest uninstall  remove it
```

On GNOME or KDE (Wayland), the focused-window bridge is a one-time setup:
`crowsnest focus-bridge`, or Settings -> Collection -> FOCUS -> SET UP. It copies
the bundled GNOME extension / KWin script and enables it; GNOME needs a log out
and back in. The strip's PIN button holds the current app as the subject when
focus moves. [docs/focus.md](docs/focus.md) covers every provider, the pin and
the status line. Everything else works without the bridge.

### What the installer does, and how to check it first

The one-liner is a shell script you can read before running it, and it can
show its plan or prove its download without installing anything:

```sh
sh install.sh --dry-run   # every path it would write, nothing is touched
sh install.sh --verify    # download + sha256 against the release manifest
```

`--dry-run` prints the platform, the download URL, the install directory, the
command path, the service file and what `uninstall` would remove. It
downloads nothing and changes nothing. `--verify` fetches the artifact that
would be installed, hashes it, compares it with the release's `SHA256SUMS`
(or the per-asset `.sha256` sidecar on macOS and Windows), and installs
nothing. The checksum proves the bytes; the manifest is also signed with
Sigstore keyless by the release workflow, so the publisher can be checked
without a key:

```sh
bash cpp/packaging/verify_release.sh --all
```

The macOS and Windows installers themselves are not Apple/Microsoft-signed
yet, so Gatekeeper and SmartScreen still warn once. [docs/verify.md](docs/verify.md)
has the exact commands and what the signature does and does not prove.

On Linux **no root is needed**: the app goes to `~/.local/opt/crowsnest`, the
command to `~/.local/bin/crowsnest`, the user unit to
`~/.config/systemd/user/`, and the autostart entry to `~/.config/autostart/`
only when you pass `--autostart`. Your `~/.config/crowsnest/` is never
written by the installer. macOS uses `sudo` only to write `/Applications` and
`/usr/local/bin` (it falls back to `~/Applications` and a direct bundle path
without admin rights). Windows writes `%LOCALAPPDATA%\Crowsnest`, two shims
in `%LOCALAPPDATA%\Microsoft\WindowsApps`, and a `HKCU` Run value only with
`-Autostart`.

Nothing starts by itself: the installer leaves the HUD stopped, and
`crowsnest uninstall` reverses every one of those writes.

## Capabilities

The console has 35 pages, in rail order: Overview, Metrics, Alerts, Incidents,
SLO, Processes, Memory, Disks, GPU, Sensors, Host, Network, Network Path,
Containers, Kubernetes, Services, Logs, Errors, Dependencies, Software,
Endpoints, Synthetic, Instrumentation, Integrations, Traces, Profiles,
Databases, Security, History, Timeline, Cost, Cloud, Fleet, Team, Settings.

<table>
<tr><th align="left">Area</th><th align="left">What it shows</th><th align="left">Linux</th><th align="left">macOS</th><th align="left">Windows</th></tr>
<tr><td><b>Focus strip</b></td><td>The app in front with its PID, CPU, memory, threads, file descriptors and context switches, plus the runtime it is written in</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Overview</b></td><td>Host and app history on one page, with a tick on the chart for every alert, restart and change, and a MY BOARD of pinned widgets with sparklines</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Integrations</b></td><td>Every source this build can read, its live or ready or gated state, and a first-run checklist that can be dismissed and restored</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Processes</b></td><td>Per process CPU, memory, sockets, listening ports, block I/O and the verbs that act on them</td><td>yes</td><td>partial</td><td>partial</td></tr>
<tr><td><b>Kernel depth</b></td><td>Per connection TCP diagnostics, kernel limit pressure, cgroup peaks and OOM counts, PSI, namespaces</td><td>yes</td><td>gated</td><td>partial</td></tr>
<tr><td><b>Containers</b></td><td>Docker state, CPU, memory, network, block I/O and start, stop, restart</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Kubernetes</b></td><td>Pods, deployments, nodes, pod metrics, cost, deprecated APIs and kubeconfig contexts</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Services</b></td><td>systemd, launchd or SCM units with their failures, restarts and restart verb</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Logs and errors</b></td><td>journald, unified log or EventLog with parsed facets, grouping, secret detection and a threat scan</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Traces</b></td><td>OTLP over HTTP with a service map and per service latency</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Databases</b></td><td>PostgreSQL cache hit, commits, rollbacks, deadlocks and the slowest statements</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Hardware</b></td><td>GPU utilization, VRAM and per process GPU use; temperatures, fans, power, battery</td><td>yes</td><td>partial</td><td>partial</td></tr>
<tr><td><b>Security</b></td><td>Sandbox exposure and hardening findings, file integrity, log based threats</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>History and timeline</b></td><td>A bounded ring you can rewind, one stream of every change, CSV and JSON export</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Cost and cloud</b></td><td>Cluster cost model and right sizing, cloud identity, the whole account with per instance detail (one or several AWS profiles, each row naming its account, desired vs actual Auto Scaling capacity, a required-tag audit), billed spend with the per-team split</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Fleet</b></td><td>Several machines polling each other, or agentless over ssh, with <code>role</code>/<code>env</code>/<code>team</code> labels you author, a filter that scopes the tiles, and the same labels on the scrape</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Team</b></td><td>The relay's fleet and incident queue, read with the machine's own token, with acknowledge, close and silence from the HUD, and a preview of the workspace's public status page</td><td>yes</td><td>yes</td><td>yes</td></tr>
<tr><td><b>Identity</b></td><td>A machine name and labels you author in Settings, used on the fleet page and in the next relay report</td><td>yes</td><td>yes</td><td>yes</td></tr>
</table>

Live means the card is real on that platform. Partial means some collectors or
verbs are replaced by the closest honest analogue. Gated means the OS exposes no
unprivileged equivalent, and the card says so instead of showing an empty box.
[docs/macos.md](docs/macos.md) and [docs/windows.md](docs/windows.md) list every
card and every gate.

## Tour

<img src="docs/hud.png" alt="The compact strip: focused app, PID, CPU, memory, Docker and Kubernetes badges" width="430" />

**The strip is the front door.** It names the app you are in, what it costs and
whether containers or Kubernetes need attention, and it never takes focus. One
click opens the console at the last place you left it.

**MY BOARD is the part you choose.** Pin the readings you check first, from a
fixed catalogue of real measurements: app and host CPU, memory, load, network,
disk, containers, pods, processes and cloud spend. Every tile carries a small
sparkline, a missing reading stays a dash rather than a zero, and HOST,
CONTAINERS, WEB and SPEND presets fill the board in one press. The pins and
their order survive a restart.

<img src="docs/shots/timeline.webp" alt="Timeline page listing alerts, restarts, container and file events" width="1000" />

**The timeline answers "why did this spike".** Alerts, restarts, container
changes, file changes and Kubernetes events land in one stream. Click an event
and the console narrows to that instant. Charts carry the same events as ticks,
so the spike and its cause are read together.

<img src="docs/shots/kubernetes.webp" alt="Kubernetes page with pods, deployments, nodes and cost" width="1000" />

**Kubernetes without a second agent.** Pods, deployments, nodes, pod metrics,
deprecated APIs and a cost model read through the kubectl you already have.
Problem pods and their events are surfaced before the whole page.

<img src="docs/shots/cloud.webp" alt="Cloud page showing the account inventory, its chart and the selected instance detail" width="1000" />

**The box itself, priced, and the whole account beside it.** Instance identity
comes from the local metadata service, rates from a file you import, spend from
the provider CLI you already logged in to. On AWS the inventory is the whole
account: one call names the account, another lists the enabled regions, then one
`describe-instances` per region, so an instance started anywhere appears.
`[cloud] identity=auto` takes the account from that same CLI login, which is
what makes the page work on a laptop with no metadata service. Selecting an
instance shows what the provider reported: the AMI and the distribution it
runs, vCPU and memory, the key pair, the IAM role, security groups, VPC,
subnet, both addresses, the root device, tenancy, monitoring, IMDSv2 state, CPU
credit mode and tags. The page never starts, stops or terminates an instance,
never reads or stores credentials, and the line above CHECK NOW states exactly
what it runs.

## Platforms

Linux is the primary target and every view is live there. macOS and Windows are
beta with native collectors: host, processes, sockets, disk I/O, services, logs,
security posture and the console work, while the surfaces their kernel does not
expose are replaced or gated.

<table>
<tr><th align="left">Distribution</th><th align="left">Distribution package</th><th align="left">Portable bundle</th><th align="left">Note</th></tr>
<tr><td>Ubuntu 24.04 and 26.04</td><td>yes</td><td>yes</td><td></td></tr>
<tr><td>Ubuntu 22.04</td><td>yes</td><td>yes</td><td>also install libgl</td></tr>
<tr><td>Debian 12 and 13</td><td>yes</td><td>yes</td><td></td></tr>
<tr><td>Fedora 42 and 44</td><td>yes</td><td>yes</td><td></td></tr>
<tr><td>RHEL 9, Rocky 9, Alma 9</td><td>yes</td><td>yes</td><td>Qt 6 from EPEL</td></tr>
<tr><td>Arch, Manjaro, CachyOS</td><td>yes</td><td>yes</td><td></td></tr>
<tr><td>openSUSE Tumbleweed</td><td>yes</td><td>yes</td><td></td></tr>
<tr><td>Alpine</td><td>yes</td><td>no</td><td>musl build from source</td></tr>
</table>

The portable bundle needs glibc 2.34 or newer on 64-bit x86-64 or arm64 (the
installer picks the matching asset and refuses a mismatched one before
extraction). macOS 12 or newer is supported, and Windows 10 and 11. Every
release is built and tested on the three platform runners — plus a native
arm64 Linux runner — and installed from scratch in clean containers of the
target architecture, not only on the machine it was written on.

## Configuration

Settings live in `config.ini` under the platform config directory, with
`~/.config/crowsnest/config.ini` on Linux. Everything has a working default, so
the app runs with no file at all. The surfaces worth knowing:

```ini
[metrics]
enabled = true
port = 9107
token = a shared secret, or empty for loopback only

[webhook]
enabled = false
url = https://your.receiver/hook

[remote]
enabled = false
url = https://relay.example.com
token = your ingest token

[cloud]
enabled = true
identity = auto
```

`[cloud]` turns the metadata read and the provider CLI on or off, and
`identity = auto` takes the AWS account and region from the CLI login, `[fleet]`
carries peers, `[overlay]` the strip position, `[alerts]` the monitor thresholds
and `[theme]` the accent and backdrop. The full key list is in
[docs/manual.md](docs/manual.md).

## FAQ

<details>
<summary><strong>Does it need root?</strong></summary>

No. Crowsnest reads what your user is allowed to read and says so when a surface
is out of reach, such as another user's sockets. A couple of surfaces can use
`sudo crowsnest` for more detail.
</details>

<details>
<summary><strong>Does it send anything anywhere?</strong></summary>

Nothing goes to us. The optional calls are ones you configure: the local
Prometheus endpoint, an alert webhook, the relay reporter, and the cloud CLI and
metadata read that the Cloud page documents and can switch off.
</details>

<details>
<summary><strong>What does the paid relay add?</strong></summary>

Shared state that outlives a closed laptop: fleet history, rules, paging,
on call rotas, members and billing. The desktop app is free and not gated, and
the reporter is off until you enable it. See [docs/remote.md](docs/remote.md).
</details>

<details>
<summary><strong>What does the Cloud page need?</strong></summary>

The provider's own CLI, already logged in: `aws login` for a console session,
or `aws configure` for an IAM user. Six read permissions cover everything it
asks for, listed in [docs/cloud.md](docs/cloud.md). Crowsnest never reads or
stores the credentials, and no verb in it starts, stops or terminates an
instance. A console session expires after a while; running `aws login` again
restores it.
</details>

<details>
<summary><strong>Which Qt and compiler does it need?</strong></summary>

Qt 6.2 or newer, C++20 and CMake 3.16. The portable bundle and the packages ship
their own Qt, so a stock desktop needs no toolchain.
</details>

<details>
<summary><strong>Uninstall?</strong></summary>

`crowsnest uninstall` removes the binary, the launcher, the service unit and the
autostart entry. Your config and cache stay, so a reinstall picks up where you
left off.
</details>

## Documentation

* [docs/manual.md](docs/manual.md): install variants, compatibility, advanced configuration, troubleshooting
* [docs/macos.md](docs/macos.md) and [docs/windows.md](docs/windows.md): per platform notes and feature matrices
* [docs/cloud.md](docs/cloud.md): cloud identity, rates and billed spend
* [docs/fleet.md](docs/fleet.md): several machines in one console
* [docs/remote.md](docs/remote.md): the relay reporter and its privacy rules
* [docs/focus.md](docs/focus.md): every focus provider, the one-time bridge setup, the PIN and the status line
* [docs/verify.md](docs/verify.md): verify a release's Sigstore-signed manifest, and the OS-code-signing status
* [docs/pricing.md](docs/pricing.md): what is free (the app and a relay you run) and what the managed relay costs
* [docs/build.md](docs/build.md): build from source and the package gate

## Contributing

Issues and pull requests are welcome. [CONTRIBUTING.md](CONTRIBUTING.md) covers
the build, the tests and the review expectations. Report security problems
through [SECURITY.md](SECURITY.md).

## License

MIT. See [LICENSE](LICENSE).
