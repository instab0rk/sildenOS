// A lid switch whose answer takes 60 ms, as some embedded controllers do (tests/vm/lag.py)
DefinitionBlock ("slow.aml", "SSDT", 2, "SILDEN", "SLOW", 1)
{
    Scope (\_SB)
    {
        Device (LID0)
        {
            Name (_HID, EisaId ("PNP0C0D"))
            Method (_LID, 0, Serialized) { Sleep (60) Return (One) }
        }
    }
}
