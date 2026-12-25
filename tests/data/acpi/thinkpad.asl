// A pretend ThinkPad controller for the emulator (tests/vm/thinkpad.py). Its registers are in memory at 0x60000, laid out as in the
// real one: 0x2F how the fan runs, 0x78 the temperature, 0x84 and 0x85 how fast it turns.
DefinitionBlock ("", "SSDT", 2, "SILDEN", "THINKFAN", 1)
{
    Scope (\_SB)
    {
        Device (EC0)
        {
            Name (_HID, "TEST0C09")
            OperationRegion (ECOR, SystemMemory, 0x60000, 0x100)
            Field (ECOR, ByteAcc, NoLock, Preserve) { Offset (0x2F), HFSP, 8, Offset (0x78), TMP0, 8 }
            Device (HKEY) { Name (_HID, EisaId ("LEN0268")) }
        }
        Device (TPAD) { Name (_HID, EisaId ("LEN2068")) }
    }
    Scope (\_TZ)
    {
        ThermalZone (THM0) { Method (_TMP, 0, Serialized) { Local0 = \_SB.EC0.TMP0  If ((Local0 == Zero)) { Local0 = 45 } Return ((2732 + (Local0 * 10))) } }
    }
}
