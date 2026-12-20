# efserver — SW:GB server-relay server

Standalone UDP relay/scheduler for the server-relay networking layer
(see `docs/server-relay-design.md`). Runs on Linux (WSL2 test box); no
dependencies beyond libc.

## Build

```
make
```

## Run

```
./efserver [port]        # default 4380/udp; second arg = verbosity (1 = default, 0 = quiet)
```

Single session ("room"), up to 8 human members. Members that stay silent for
10 s are dropped and announced to the room with `DROPPED{slot}`.

## Windows host: UDP loopback relay

Windows 10 + WSL2 NAT mode cannot forward loopback UDP into WSL2 (mirrored
networking needs Windows 11 22H2+). `udp_relay.py` on the Windows host owns
`127.0.0.1:4380`, forwards datagrams to efserver inside WSL2, and re-resolves
the WSL2 IP every 30 s so it survives WSL restarts.

One-time registration (runs at logon, hidden):

```
schtasks /Create /F /TN "efserver-udp-relay" /SC ONLOGON ^
  /TR "pythonw C:\Users\Vasya\source\repos\efpatch\server\udp_relay.py"
schtasks /Run /TN "efserver-udp-relay"
```

## Deploy (test environment)

```
python deploy_test.py            # uses ssh root@localhost (paramiko)
```

Uploads sources, `make`s, restarts efserver, and runs the two-client smoke
test inside WSL2. Leaves efserver running.

## Test suite

One runner for everything server-side (`run_tests.py`, paramiko):

```
python run_tests.py                    # deploy + all suites
python run_tests.py --suite relocate   # a single suite
python run_tests.py --no-deploy        # binaries current, skip upload/make
```

Suites:
- `basic` - 2 clients, one server: WELCOME/slots/DATA fan-out/PROBE/HEARTBEAT
  + SLOTTABLE broadcast. Runs from the Windows host THROUGH the relay
  (validates the full game path).
- `rooms` - two concurrent lobbies: slot isolation, no cross-room leak, BYE
  seat reuse. Through the relay.
- `relocate` - two peer-configured efservers inside the box: REPORT ->
  RELOCATE -> room re-formed on the peer -> straggler REDIRECT. Runs inside
  WSL2; the systemd service is stopped for the duration and restored after.

`test_client.py` is the client library behind the modes (`basic`/`rooms`/
`relocate`) and can also be driven standalone:

```
python3 test_client.py 127.0.0.1 4380                # basic, inside WSL2
python3 test_client.py 127.0.0.1 4380 rooms          # concurrent lobbies
python3 test_client.py 127.0.0.1 4380 relocate       # relocation (2 peers)
```

The in-engine (shim) behaviour - lobby lifecycle, countdown lock, inject
health - is verified manually: launch two game instances and check the client
logs (`Game\Logs\efpatch_*.log`) for the `world: time=... turn=...` trace
(1 Hz; a frozen `world_time` is a stalled lockstep), the countdown
lock/unlock lines, and the absence of inject drops.
