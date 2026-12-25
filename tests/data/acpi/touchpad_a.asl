// Like a Lenovo Yoga with an AMD Ryzen: an ELAN touchpad under the second DesignWare I2C controller (AMDI0010),
// _HID chosen by a method, _CID "PNP0C50", the HID descriptor address from _DSM, and an AMD GPIO line (AMDI0030).
// Used by tests/host/touchpad_test.sh with the real driver code; also a keyboard-backlight-like device that is switched off.
DefinitionBlock ("", "DSDT", 2, "SILDEN", "TPTEST", 1)
{
    Scope (\_SB)
    {
        Name (TPVD, 1)
        Device (GPIO)
        {
            Name (_HID, "AMDI0030")
            Name (_CID, "AMDI0030")
            Name (_UID, 0)
            Name (_CRS, ResourceTemplate () {
                Interrupt (ResourceConsumer, Level, ActiveLow, Shared, ,, ) { 7 }
                Memory32Fixed (ReadWrite, 0xFED81500, 0x00000400)
            })
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }
        Device (I2CA)
        {
            Name (_HID, "AMDI0010")
            Name (_UID, 0)
            Name (_CRS, ResourceTemplate () {
                Interrupt (ResourceConsumer, Edge, ActiveHigh, Exclusive, ,, ) { 10 }
                Memory32Fixed (ReadWrite, 0xFEDC2000, 0x00001000)
            })
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }
        Device (I2CB)
        {
            Name (_HID, "AMDI0010")
            Name (_UID, 1)
            Name (PSTA, 3)
            Name (_CRS, ResourceTemplate () {
                Interrupt (ResourceConsumer, Edge, ActiveHigh, Exclusive, ,, ) { 11 }
                Memory32Fixed (ReadWrite, 0xFEDC3000, 0x00001000)
            })
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
            Method (_PS0, 0, NotSerialized) { PSTA = 0 }
            Method (_PS3, 0, NotSerialized) { PSTA = 3 }
            Device (TPD0)
            {
                Method (_HID, 0, NotSerialized)
                {
                    If (TPVD == 1) { Return ("ELAN0643") }
                    Return ("SYNA2BA6")
                }
                Name (_CID, "PNP0C50")
                Name (_UID, 1)
                Name (_S0W, 3)
                Method (_STA, 0, NotSerialized) { Return (0x0F) }
                Method (_CRS, 0, Serialized)
                {
                    Name (RBUF, ResourceTemplate () {
                        I2cSerialBusV2 (0x0015, ControllerInitiated, 400000, AddressingMode7Bit, "\\_SB.I2CB", 0x00, ResourceConsumer, , Exclusive, )
                        GpioInt (Level, ActiveLow, Exclusive, PullUp, 0x0000, "\\_SB.GPIO", 0x00, ResourceConsumer, , ) { 9 }
                    })
                    Return (RBUF)
                }
                Method (_DSM, 4, Serialized)
                {
                    If ((Arg0 == ToUUID ("3cdff6f7-4267-4555-ad05-b30a3d8938de")))
                    {
                        If ((Arg2 == Zero))
                        {
                            If ((Arg1 == One)) { Return (Buffer (One) { 0x03 }) }
                            Return (Buffer (One) { 0x00 })
                        }
                        If ((Arg2 == One)) { Return (0x01) }
                    }
                    Return (Buffer (One) { 0x00 })
                }
            }
        }
        Device (I2CC)                        // a sensor behind the first controller, absent on this model
        {
            Name (_HID, "SMO91D0")
            Name (_CID, "PNP0C50")
            Method (_STA, 0, NotSerialized) { Return (Zero) }
            Name (_CRS, ResourceTemplate () {
                I2cSerialBusV2 (0x0028, ControllerInitiated, 100000, AddressingMode7Bit, "\\_SB.I2CA", 0x00, ResourceConsumer, , Exclusive, )
            })
        }
    }
}
