/* Generated SBE (Simple Binary Encoding) message codec. */
package hsmatch.sbe;

@SuppressWarnings("all")
public enum RejectReason
{
    None((short)0),

    InvalidPrice((short)1),

    InvalidQty((short)2),

    DuplicateClOrdId((short)3),

    UnknownOrder((short)4),

    NoChange((short)5),

    PoolExhausted((short)6),

    /**
     * To be used to represent not present or null.
     */
    NULL_VAL((short)255);

    private final short value;

    RejectReason(final short value)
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
    public static RejectReason get(final short value)
    {
        switch (value)
        {
            case 0: return None;
            case 1: return InvalidPrice;
            case 2: return InvalidQty;
            case 3: return DuplicateClOrdId;
            case 4: return UnknownOrder;
            case 5: return NoChange;
            case 6: return PoolExhausted;
            case 255: return NULL_VAL;
        }

        throw new IllegalArgumentException("Unknown value: " + value);
    }
}
