# polar test suite

These tests do **not** need a running Roblox client.

| file | what it does |
| --- | --- |
| `fake_target.cpp` | Spawns a fake process that allocates memory in the exact layout Roblox uses (instances, class descriptors, `std::string` names, primitives, humanoids, an R15 character tree). |
| `selftest.cpp` | Attaches to the fake target and verifies the memory layer, the instance tree walker, both possible children-vector layouts and the entity cache. |
| `mathtest.cpp` | Verifies the CFrame matrix convention (`right`/`up`/`forward`), the `lookat` matrix and the `world_to_screen` projection. |
| `raycasttest.cpp` | Verifies the raycast silent aim offsets, the attached `Cheat::Features::RaycastSilent` interface and that install/remove/set_active behave safely when no game is attached. |
| `probe.cpp` | Attaches to a **real** `RobloxPlayerBeta.exe` and dumps the instance tree, the view projection matrix and the camera. Useful to check whether the offsets still match the installed client. |

## running

```
tests\run_tests.bat
```

The script builds everything with `cl.exe` into `tests\bin` and runs the
automated suites. Both print one line per check and exit with a non zero code
if a check fails.

## probing a live client

```
tests\bin\probe.exe
```

Run `RobloxPlayerBeta.exe` first, then run `probe.exe` from the same folder.
It prints the resolved datamodel / visual engine, the raw instance header, the
children container and the whole service list. If the class or instance names
show up as `unknown`, the installed Roblox version does not match
`source\engine\offsets\offsets.hpp` and the offsets have to be updated.
