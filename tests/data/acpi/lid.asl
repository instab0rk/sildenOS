// A pretend lid for the emulator: _LID reads CMOS byte 0x7C (0 = open). tests/vm/sleep.py closes it from inside.
DefinitionBlock ("", "SSDT", 2, "SILDEN", "LIDTEST", 1)
{
    Scope (\_SB)
    {
        Device (LID0)
        {
            Name (_HID, EisaId ("PNP0C0D"))
            OperationRegion (CMS, SystemIO, 0x70, 2)
            Field (CMS, ByteAcc, NoLock, Preserve) { IDX, 8, DAT, 8 }
            Method (_LID, 0, Serialized)
            {
                IDX = 0x7C
                If (DAT == 0) { Return (1) }
                Return (0)
            }
        }
    }
}
