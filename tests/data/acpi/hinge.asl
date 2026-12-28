// A pretend Lenovo hinge for the emulator (tests/vm/fold.py): the WMI device with the "Yoga mode" method, written the way laptop firmware does it.
// The mode (1 laptop, 2 tablet, 3 on its keyboard, 4 tent) is CMOS byte 0x7C.
DefinitionBlock ("", "SSDT", 2, "SILDEN", "HINGE", 1)
{
    Scope (\_SB)
    {
        OperationRegion (HCMS, SystemIO, 0x70, 2)
        Field (HCMS, ByteAcc, NoLock, Preserve) { HIDX, 8, HDAT, 8 }
        Device (WMIY)
        {
            Name (_HID, EisaId ("PNP0C14"))
            Name (_UID, "YMC")
            Name (_WDG, Buffer (40) {
                0x99, 0x9D, 0x12, 0x06, 0x83, 0x60, 0x64, 0x41, 0x81, 0xAD, 0xF0, 0x92, 0xF9, 0xD7, 0x73, 0xA6, 0xD0, 0x00, 0x01, 0x08,      // the event
                0x6E, 0xEE, 0xB0, 0x09, 0xFD, 0xC3, 0x43, 0x42, 0x8D, 0xA1, 0x79, 0x11, 0xFF, 0x80, 0xBB, 0x8C, 0x59, 0x4D, 0x01, 0x02 })    // the question: WMYM
            Method (WMYM, 3, Serialized)
            {
                If (((Arg0 == Zero) && (Arg1 == One))) { CreateDWordField (Arg2, Zero, WHAT)  If ((WHAT == Zero)) { HIDX = 0x7C  Local0 = HDAT  Return (Local0) } }
                Return (0xEE)
            }
        }
    }
}
