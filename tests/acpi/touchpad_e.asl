// Laid out like the Yoga 6 (13ABR8): three possible touchpads and a touch screen, which their _STA calls present only when
// \TPOS says that a modern Windows is running (set in \OSTP, called from the PCI bus's _INI) and the firmware's variables
// TPID and TPND name the right one. One more device has ACPI code that does something impossible.
DefinitionBlock ("", "DSDT", 2, "SILDEN", "TPTESTE", 1)
{
    Name (TPOS, Zero)
    OperationRegion (OGNS, SystemMemory, 0xCCF3BE98, 0x10)
    Field (OGNS, AnyAcc, Lock, Preserve) { TPND, 8, TPID, 8 }
    Method (OSTP, 0, NotSerialized)
    {
        If (CondRefOf (\_OSI, Local0))
        {
            If (_OSI ("Windows 2009")) { TPOS = 0x50 }
            If (_OSI ("Windows 2012")) { TPOS = 0x60 }
            If (_OSI ("Windows 2015")) { TPOS = 0x70 }
            If (_OSI ("Linux")) { TPOS = 0x80 }
        }
        Return (TPOS)
    }
    Scope (\_SB)
    {
        Device (PCI0) { Name (_HID, EisaId ("PNP0A08")) Method (_INI, 0, NotSerialized) { OSTP () } }
        Device (GPIO)
        {
            Name (_HID, "AMDI0030")
            Name (_CRS, ResourceTemplate () { Interrupt (ResourceConsumer, Level, ActiveLow, Shared, ,, ) { 7 } Memory32Fixed (ReadWrite, 0xFED81500, 0x00000400) Memory32Fixed (ReadWrite, 0xFED81200, 0x00000100) })
        }
        Device (I2CA) { Name (_HID, "AMDI0010") Name (_UID, 0) Name (_CRS, ResourceTemplate () { IRQ (Edge, ActiveHigh, Exclusive, ) { 10 } Memory32Fixed (ReadWrite, 0xFEDC2000, 0x00001000) }) }
        Device (I2CB) { Name (_HID, "AMDI0010") Name (_UID, 1) Name (_CRS, ResourceTemplate () { IRQ (Edge, ActiveHigh, Exclusive, ) { 11 } Memory32Fixed (ReadWrite, 0xFEDC3000, 0x00001000) }) }
        Device (I2CC) { Name (_HID, "AMDI0010") Name (_UID, 2)
            Device (ODD0) { Name (_HID, "ODDD0001") Name (_CID, "PNP0C50") Name (PKG, Package (2) { 1, 2 }) Method (_STA, 0, NotSerialized) { Local0 = 9 Return (DerefOf (PKG [Local0])) } }
            Device (ECSH) { Name (_HID, "ENES6243") Name (_CID, "PNP0C50") Method (_DSM, 4, Serialized) { Return (0x20) } }
        }
        Method (HDSM, 2, Serialized) { If ((Arg0 == ToUUID ("3cdff6f7-4267-4555-ad05-b30a3d8938de"))) { Return (Arg1) } Return (Buffer (One) { 0x00 }) }
        Scope (I2CB)
        {
            Device (TPN1)
            {
                Name (_HID, "WACF2200") Name (_CID, "PNP0C50")
                Method (_CRS, 0, NotSerialized) { Name (RBUF, ResourceTemplate () {
                    I2cSerialBusV2 (0x000A, ControllerInitiated, 0x00061A80, AddressingMode7Bit, "\\_SB.I2CB", 0x00, ResourceConsumer, , Exclusive, )
                    GpioInt (Level, ActiveLow, Shared, PullUp, 0x0000, "\\_SB.GPIO", 0x00, ResourceConsumer, , ) { 0x0082 } }) Return (RBUF) }
                Method (_STA, 0, NotSerialized) { If (((TPOS >= 0x60) & (TPND == 0xC2))) { Return (0x0F) } Return (Zero) }
                Method (_DSM, 4, Serialized) { Return (HDSM (Arg0, One)) }
            }
        }
        Scope (I2CA)
        {
            Device (TPDD)
            {
                Name (_HID, "MSFT0004") Name (_CID, "PNP0C50")
                Method (_CRS, 0, NotSerialized) { Name (RBUF, ResourceTemplate () {
                    I2cSerialBusV2 (0x002C, ControllerInitiated, 0x00061A80, AddressingMode7Bit, "\\_SB.I2CA", 0x00, ResourceConsumer, , Exclusive, )
                    GpioInt (Level, ActiveLow, ExclusiveAndWake, PullUp, 0x0000, "\\_SB.GPIO", 0x00, ResourceConsumer, , ) { 0x0009 } }) Return (RBUF) }
                Method (_STA, 0, NotSerialized) { If (((TPOS >= 0x60) & (TPID == 0x04))) { Return (0x0F) } Return (Zero) }
                Method (_DSM, 4, Serialized) { Return (HDSM (Arg0, 0x20)) }
            }
            Device (TPDE)
            {
                Name (_HID, "MSFT0005") Name (_CID, "PNP0C50")
                Method (_CRS, 0, NotSerialized) { Name (RBUF, ResourceTemplate () {
                    I2cSerialBusV2 (0x0015, ControllerInitiated, 0x00061A80, AddressingMode7Bit, "\\_SB.I2CA", 0x00, ResourceConsumer, , Exclusive, )
                    GpioInt (Level, ActiveLow, ExclusiveAndWake, PullUp, 0x0000, "\\_SB.GPIO", 0x00, ResourceConsumer, , ) { 0x0009 } }) Return (RBUF) }
                Method (_STA, 0, NotSerialized) { If (((TPOS >= 0x60) & (TPID == 0x05))) { Return (0x0F) } Return (Zero) }
                Method (_DSM, 4, Serialized) { Return (HDSM (Arg0, One)) }
            }
        }
    }
}
