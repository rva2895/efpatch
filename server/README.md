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

## Smoke test

Inside WSL2:

```
python3 test_client.py 127.0.0.1 4380
```

Through the Windows relay (validates the full game path):

```
python test_client.py 127.0.0.1 4380
```

Both should print `SUMMARY: PASS`.
