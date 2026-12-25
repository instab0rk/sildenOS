// A pretend laptop battery for the emulator (tests/vm/battery.py), written the way laptop firmware does it.
// BAT0: _BIX (ACPI 4), 50000 mWh new, 45000 mWh now, 123 cycles. Its charge in percent is CMOS byte 0x7D (0 = 80 %),
// its state CMOS byte 0x7E (0 or 1 = on battery, 2 = charging). The mains adapter is plugged in while charging.
// BAT1: the old _BIF form, and not inserted (_STA without the "present" bit).
DefinitionBlock ("", "SSDT", 2, "SILDEN", "BATTEST", 1)
{
    Scope (\_SB)
    {
        OperationRegion (BCMS, SystemIO, 0x70, 2)
        Field (BCMS, ByteAcc, NoLock, Preserve) { BIDX, 8, BDAT, 8 }
        Method (BPCT, 0, Serialized) { BIDX = 0x7D  Local0 = BDAT  If ((Local0 == Zero)) { Local0 = 80 } Return (Local0) }
        Method (BSTA, 0, Serialized) { BIDX = 0x7E  Local0 = BDAT  If ((Local0 == Zero)) { Local0 = One } Return (Local0) }
        Device (ADP1)
        {
            Name (_HID, "ACPI0003")
            Method (_PSR, 0, NotSerialized) { If ((BSTA () == 2)) { Return (One) } Return (Zero) }
        }
        Device (BAT0)
        {
            Name (_HID, EisaId ("PNP0C0A"))
            Name (_UID, Zero)
            Method (_STA, 0, NotSerialized) { Return (0x1F) }
            Name (BIXP, Package (20) { Zero, Zero, 50000, 45000, One, 11550, 2250, 450, 123, 95000, 0xFFFFFFFF, 0xFFFFFFFF,
                                       0xFFFFFFFF, 0xFFFFFFFF, 100, 100, "SILDEN-TEST", "0042", "LiP", "SildenOS" })
            Method (_BIX, 0, NotSerialized) { Return (BIXP) }
            Method (_BST, 0, Serialized)
            {
                Name (PKG, Package (4) { One, 9000, Zero, 11900 })
                PKG [Zero] = BSTA ()
                PKG [2] = (BPCT () * 450)
                Return (PKG)
            }
        }
        Device (BAT1)
        {
            Name (_HID, EisaId ("PNP0C0A"))
            Name (_UID, One)
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
            Method (_BIF, 0, NotSerialized) { Return (Package (13) { One, 4000, 3800, One, 11100, 400, 100, 10, 10, "SECOND", "1", "LiP", "X" }) }
            Method (_BST, 0, NotSerialized) { Return (Package (4) { Zero, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF }) }
        }
    }
}
