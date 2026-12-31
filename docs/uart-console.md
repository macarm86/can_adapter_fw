# UART console

A text console on J2: 115200 baud, 8N1, 3.3 V logic. Any serial terminal works.

| J2 | USB-UART adapter |
|---|---|
| 1, GND | GND |
| 2, RX | TX |
| 3, TX | RX |

Do not connect the adapter's supply pin: the board is powered from J1.

Type a command and press Enter. Backspace works. The console answers `ok`, the
requested values, or a line that starts with `error:` or `usage:`, and then
prints the `> ` prompt.

## Commands

| Command | What it does |
|---|---|
| `help` | List the commands |
| `status` | Node ID, uptime, CAN state and counters, free memory |
| `nodes` | Other nodes on the bus: ID, health, uptime, name |
| `monitor` | Show all CAN frames, sent and received, until a key is pressed |
| `monitor 96` | Show the frames sent by node 96 only |
| `battery` | Simulated battery values and message rates |
| `set <name> <value>` | Change a battery value |
| `set cell <1..6> <volts>` | Change the voltage of one cell |
| `rate <message> <Hz>` | Change how often a message is sent, 0 turns it off |

Changes are lost on reset.

### Values for `set`

| Name | Range | Unit |
|---|---|---|
| `voltage` | 0..30 | V, whole pack; sets all cells to the same voltage |
| `current` | -500..500 | A, positive when discharging |
| `temp` | -50..150 | °C |
| `soc` | 0..100 | % |
| `soh` | 0..100 | % |
| `cycles` | 0..65535 | |

### Messages for `rate`

| Name | DroneCAN message | Default |
|---|---|---|
| `info` | `uavcan.equipment.power.BatteryInfo` | 1 Hz |
| `continuous` | `ardupilot.equipment.power.BatteryContinuous` | 1 Hz |
| `cells` | `ardupilot.equipment.power.BatteryCells` | 1 Hz |
| `periodic` | `ardupilot.equipment.power.BatteryPeriodic` | 0.2 Hz |
| `all` | All of the above | |

The maximum is 50 Hz.

## Reading `monitor`

```
 96 > all msg 1092  CA 9C 00 00 7D 4D 6E 91
 10 > 86  req 1     C0
```

The columns are the source node, the destination, the kind of transfer, the
DroneCAN data type ID, and the frame data. The last byte of the data is the
DroneCAN tail byte. On a busy bus the UART cannot keep up with all frames;
`monitor` says at the end how many were not shown.
