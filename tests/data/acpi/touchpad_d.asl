// Firmware that can hang: the touchpad's I2C controller is off until its _PS0 runs, and _PS0 waits in a loop for the
// hardware to say it is on (as AMD power-up code does). A second HID device has an _STA that never finishes.
// Used by tests/host/touchpad_test.sh: with working hardware the driver must switch the controller on; with hardware that
// never answers, and with the endless _STA, it must give up after a while instead of hanging the PC.
DefinitionBlock ("", "DSDT", 2, "SILDEN", "TPTESTD", 1)
{
    Scope (\_SB)
    {
        Device (GPIO)
        {
            Name (_HID, "AMDI0030")
            Name (_CRS, ResourceTemplate () { Memory32Fixed (ReadWrite, 0xFED81500, 0x00000400) })
        }
        Device (SPIN)
        {
            Name (_HID, "XXXX0001")
            Name (_CID, "PNP0C50")
            Method (_STA, 0, Serialized) { Local0 = Zero  While (One) { Local0++ } Return (0x0F) }
        }
        Device (I2CB)
        {
            Name (_HID, "AMDI0010")
            Name (_UID, 1)
            Name (_CRS, ResourceTemplate () { Memory32Fixed (ReadWrite, 0xFEDC3000, 0x00001000) })
            OperationRegion (PWR, SystemMemory, 0xFEDC9000, 4)
            Field (PWR, DWordAcc, NoLock, Preserve) { PWRS, 32 }
            Method (_PS0, 0, Serialized) { PWRS = One  While ((PWRS != 3)) { Sleep (1) } }
            Device (TPD0)
            {
                Name (_HID, "ELAN0643")
                Name (_CID, "PNP0C50")
                Name (_CRS, ResourceTemplate () {
                    I2cSerialBusV2 (0x0015, ControllerInitiated, 400000, AddressingMode7Bit, "\\_SB.I2CB", 0x00, ResourceConsumer, , Exclusive, )
                    GpioInt (Level, ActiveLow, Exclusive, PullUp, 0x0000, "\\_SB.GPIO", 0x00, ResourceConsumer, , ) { 9 }
                })
                Method (_DSM, 4, Serialized)
                {
                    If ((Arg0 == ToUUID ("3cdff6f7-4267-4555-ad05-b30a3d8938de"))) { If ((Arg2 == One)) { Return (One) } Return (Buffer (One) { 0x03 }) }
                    Return (Buffer (One) { 0x00 })
                }
            }
        }
    }
}
