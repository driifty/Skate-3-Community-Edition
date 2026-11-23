# Community Edition patch runtime

`SCEPatchRuntime.dll` is intentionally separate from the stable `XInput1_4.dll`
proxy. The proxy only discovers and loads custom DLLs from the game's `Mods`
directory. The launcher stages this runtime plus enabled `.cea` files there at
launch, so patch support can be updated without rebuilding the proxy.

The parser accepts the documented, reversible subset of Cheat Engine Auto
Assembler syntax only. The engine verifies every assertion in a file before
writing, restricts targets to loaded PE images, rejects overlapping patches,
and rolls a file back if one of its writes fails.
