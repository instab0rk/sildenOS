// A pretend Lenovo fan for the emulator (tests/vm/fan.py). Its state is in memory at 0x60000, which the test changes from
// inside: +0 fan speed (hundreds of turns, as in Yoga controllers), +1 temperature, +2 fan mode, +3 command data,
// +4 the fan is broken. VPC2004 answers as Lenovo's does: mode 4 makes the fan turn.
DefinitionBlock ("", "SSDT", 2, "SILDEN", "FANTEST", 1)
{
    Scope (\_SB)
    {
        Device (EC0)
        {
            Name (_HID, "TEST0C09")
            OperationRegion (ERAM, SystemMemory, 0x60000, 8)
            Field (ERAM, ByteAcc, NoLock, Preserve) { FANS, 8, HEAT, 8, FMOD, 8, FDAT, 8, FBRK, 8 }
            Device (VPC0)
            {
                Name (_HID, EisaId ("VPC2004"))
                Method (VPCW, 2, Serialized)
                {
                    If ((Arg0 == Zero)) { FDAT = Arg1 }
                    If ((Arg0 == One))
                    {
                        If ((Arg1 == 0x2B)) { If ((FMOD == Zero)) { FMOD = One } FDAT = FMOD }
                        If ((Arg1 == 0x22)) { FMOD = FDAT  If ((FBRK == Zero)) { If ((FMOD == 4)) { FANS = 42 } Else { FANS = Zero } } }
                    }
                }
                Method (VPCR, 1, Serialized) { If ((Arg0 == One)) { Return (Zero) } Return (FDAT) }
            }
        }
    }
    Scope (\_TZ)
    {
        ThermalZone (TZ01) { Method (_TMP, 0, Serialized) { Local0 = \_SB.EC0.HEAT  If ((Local0 == Zero)) { Local0 = 45 } Return ((2732 + (Local0 * 10))) } }
    }
}
