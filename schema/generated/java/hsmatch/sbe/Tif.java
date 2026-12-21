/* Generated SBE (Simple Binary Encoding) message codec. */
package hsmatch.sbe;

@SuppressWarnings("all")
public enum Tif
{
    Gtc((short)1),

    Ioc((short)2),

    Fok((short)3),

    /**
     * To be used to represent not present or null.
     */
    NULL_VAL((short)255);

    private final short value;

    Tif(final short value)
    {
        this.value = value;
    }

    /**
     * The raw encoded value in the Java type representation.
     *
     * @return the raw value encoded.
     */
    public short value()
    {
        return value;
    }

    /**
     * Lookup the enum value representing the value.
     *
     * @param value encoded to be looked up.
     * @return the enum value representing the value.
     */
    public static Tif get(final short value)
    {
        switch (value)
        {
            case 1: return Gtc;
            case 2: return Ioc;
            case 3: return Fok;
            case 255: return NULL_VAL;
        }

        throw new IllegalArgumentException("Unknown value: " + value);
    }
}
