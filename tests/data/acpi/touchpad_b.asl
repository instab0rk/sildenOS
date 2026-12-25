// Another way firmware writes it: the touchpad at \_SB, _CID as an EisaId number, the older I2cSerialBus form,
// a plain interrupt instead of a GPIO line (so the driver has to ask the touchpad all the time), and _DSM as a Switch.
DefinitionBlock ("", "DSDT", 2, "SILDEN", "TPTESTB", 1)
{
    Scope (\_SB)
    {
        Device (I2C1)
        {
            Name (_HID, "AMDI0010")
            Name (_UID, 1)
            Method (_CRS, 0, NotSerialized)
            {
                Return (ResourceTemplate () {
                    Interrupt (ResourceConsumer, Edge, ActiveHigh, Exclusive, ,, ) { 11 }
                    Memory32Fixed (ReadWrite, 0xFEDC3000, 0x00001000)
                })
            }
        }
        Device (TPAD)
        {
            Name (_HID, "SYNA2BA6")
            Name (_CID, EisaId ("PNP0C50"))
            Name (_ADR, Zero)
            Method (_CRS, 0, Serialized)
            {
                Name (SBFI, ResourceTemplate () {
                    I2cSerialBus (0x002C, ControllerInitiated, 1000000, AddressingMode7Bit, "\\_SB.I2C1", 0x00, ResourceConsumer, , )
                    Interrupt (ResourceConsumer, Level, ActiveLow, Exclusive, ,, ) { 0x0E }
                })
                Return (SBFI)
            }
            Method (_DSM, 4, Serialized)
            {
                If ((Arg0 == ToUUID ("3cdff6f7-4267-4555-ad05-b30a3d8938de")))
                {
                    Switch (ToInteger (Arg2))
                    {
                        Case (Zero) { Return (Buffer (One) { 0x03 }) }
                        Case (One) { Return (0x20) }
                    }
                }
                Return (Buffer (One) { 0x00 })
            }
        }
    }
}
