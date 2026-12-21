/* Generated SBE (Simple Binary Encoding) message codec. */
package hsmatch.sbe;

import org.agrona.MutableDirectBuffer;

@SuppressWarnings("all")
public final class NewOrderEncoder
{
    public static final int BLOCK_LENGTH = 39;
    public static final int TEMPLATE_ID = 1;
    public static final int SCHEMA_ID = 1;
    public static final int SCHEMA_VERSION = 0;
    public static final String SEMANTIC_VERSION = "0.1";
    public static final java.nio.ByteOrder BYTE_ORDER = java.nio.ByteOrder.LITTLE_ENDIAN;

    private final NewOrderEncoder parentMessage = this;
    private MutableDirectBuffer buffer;
    private int offset;
    private int limit;

    public int sbeBlockLength()
    {
        return BLOCK_LENGTH;
    }

    public int sbeTemplateId()
    {
        return TEMPLATE_ID;
    }

    public int sbeSchemaId()
    {
        return SCHEMA_ID;
    }

    public int sbeSchemaVersion()
    {
        return SCHEMA_VERSION;
    }

    public String sbeSemanticType()
    {
        return "";
    }

    public MutableDirectBuffer buffer()
    {
        return buffer;
    }

    public int offset()
    {
        return offset;
    }

    public NewOrderEncoder wrap(final MutableDirectBuffer buffer, final int offset)
    {
        if (buffer != this.buffer)
        {
            this.buffer = buffer;
        }
        this.offset = offset;
        limit(offset + BLOCK_LENGTH);

        return this;
    }

    public NewOrderEncoder wrapAndApplyHeader(
        final MutableDirectBuffer buffer, final int offset, final MessageHeaderEncoder headerEncoder)
    {
        headerEncoder
            .wrap(buffer, offset)
            .blockLength(BLOCK_LENGTH)
            .templateId(TEMPLATE_ID)
            .schemaId(SCHEMA_ID)
            .version(SCHEMA_VERSION);

        return wrap(buffer, offset + MessageHeaderEncoder.ENCODED_LENGTH);
    }

    public int encodedLength()
    {
        return limit - offset;
    }

    public int limit()
    {
        return limit;
    }

    public void limit(final int limit)
    {
        this.limit = limit;
    }

    public static int participantId()
    {
        return 1;
    }

    public static int participantSinceVersion()
    {
        return 0;
    }

    public static int participantEncodingOffset()
    {
        return 0;
    }

    public static int participantEncodingLength()
    {
        return 4;
    }

    public static String participantMetaAttribute(final MetaAttribute metaAttribute)
    {
        if (MetaAttribute.PRESENCE == metaAttribute)
        {
            return "required";
        }

        return "";
    }

    public static long participantNullValue()
    {
        return 4294967295L;
    }

    public static long participantMinValue()
    {
        return 0L;
    }

    public static long participantMaxValue()
    {
        return 4294967294L;
    }

    public NewOrderEncoder participant(final long value)
    {
        buffer.putInt(offset + 0, (int)value, BYTE_ORDER);
        return this;
    }


    public static int clOrdIdId()
    {
        return 2;
    }

    public static int clOrdIdSinceVersion()
    {
        return 0;
    }

    public static int clOrdIdEncodingOffset()
    {
        return 4;
    }

    public static int clOrdIdEncodingLength()
    {
        return 8;
    }

    public static String clOrdIdMetaAttribute(final MetaAttribute metaAttribute)
    {
        if (MetaAttribute.PRESENCE == metaAttribute)
        {
            return "required";
        }

        return "";
    }

    public static long clOrdIdNullValue()
    {
        return 0xffffffffffffffffL;
    }

    public static long clOrdIdMinValue()
    {
        return 0x0L;
    }

    public static long clOrdIdMaxValue()
    {
        return 0xfffffffffffffffeL;
    }

    public NewOrderEncoder clOrdId(final long value)
    {
        buffer.putLong(offset + 4, value, BYTE_ORDER);
        return this;
    }


    public static int sideId()
    {
        return 3;
    }

    public static int sideSinceVersion()
    {
        return 0;
    }

    public static int sideEncodingOffset()
    {
        return 12;
    }

    public static int sideEncodingLength()
    {
        return 1;
    }

    public static String sideMetaAttribute(final MetaAttribute metaAttribute)
    {
        if (MetaAttribute.PRESENCE == metaAttribute)
        {
            return "required";
        }

        return "";
    }

    public NewOrderEncoder side(final Side value)
    {
        buffer.putByte(offset + 12, (byte)value.value());
        return this;
    }

    public static int ordTypeId()
    {
        return 4;
    }

    public static int ordTypeSinceVersion()
    {
        return 0;
    }

    public static int ordTypeEncodingOffset()
    {
        return 13;
    }

    public static int ordTypeEncodingLength()
    {
        return 1;
    }

    public static String ordTypeMetaAttribute(final MetaAttribute metaAttribute)
    {
        if (MetaAttribute.PRESENCE == metaAttribute)
        {
            return "required";
        }

        return "";
    }

    public NewOrderEncoder ordType(final OrdType value)
    {
        buffer.putByte(offset + 13, (byte)value.value());
        return this;
    }

    public static int tifId()
    {
        return 5;
    }

    public static int tifSinceVersion()
    {
        return 0;
    }

    public static int tifEncodingOffset()
    {
        return 14;
    }

    public static int tifEncodingLength()
    {
        return 1;
    }

    public static String tifMetaAttribute(final MetaAttribute metaAttribute)
    {
        if (MetaAttribute.PRESENCE == metaAttribute)
        {
            return "required";
        }

        return "";
    }

    public NewOrderEncoder tif(final Tif value)
    {
        buffer.putByte(offset + 14, (byte)value.value());
        return this;
    }

    public static int priceId()
    {
        return 6;
    }

    public static int priceSinceVersion()
    {
        return 0;
    }

    public static int priceEncodingOffset()
    {
        return 15;
    }

    public static int priceEncodingLength()
    {
        return 8;
    }

    public static String priceMetaAttribute(final MetaAttribute metaAttribute)
    {
        if (MetaAttribute.PRESENCE == metaAttribute)
        {
            return "required";
        }

        return "";
    }

    public static long priceNullValue()
    {
        return -9223372036854775808L;
    }

    public static long priceMinValue()
    {
        return -9223372036854775807L;
    }

    public static long priceMaxValue()
    {
        return 9223372036854775807L;
    }

    public NewOrderEncoder price(final long value)
    {
        buffer.putLong(offset + 15, value, BYTE_ORDER);
        return this;
    }


    public static int qtyId()
    {
        return 7;
    }

    public static int qtySinceVersion()
    {
        return 0;
    }

    public static int qtyEncodingOffset()
    {
        return 23;
    }

    public static int qtyEncodingLength()
    {
        return 8;
    }

    public static String qtyMetaAttribute(final MetaAttribute metaAttribute)
    {
        if (MetaAttribute.PRESENCE == metaAttribute)
        {
            return "required";
        }

        return "";
    }

    public static long qtyNullValue()
    {
        return -9223372036854775808L;
    }

    public static long qtyMinValue()
    {
        return -9223372036854775807L;
    }

    public static long qtyMaxValue()
    {
        return 9223372036854775807L;
    }

    public NewOrderEncoder qty(final long value)
    {
        buffer.putLong(offset + 23, value, BYTE_ORDER);
        return this;
    }


    public static int tsNsId()
    {
        return 8;
    }

    public static int tsNsSinceVersion()
    {
        return 0;
    }

    public static int tsNsEncodingOffset()
    {
        return 31;
    }

    public static int tsNsEncodingLength()
    {
        return 8;
    }

    public static String tsNsMetaAttribute(final MetaAttribute metaAttribute)
    {
        if (MetaAttribute.PRESENCE == metaAttribute)
        {
            return "required";
        }

        return "";
    }

    public static long tsNsNullValue()
    {
        return 0xffffffffffffffffL;
    }

    public static long tsNsMinValue()
    {
        return 0x0L;
    }

    public static long tsNsMaxValue()
    {
        return 0xfffffffffffffffeL;
    }

    public NewOrderEncoder tsNs(final long value)
    {
        buffer.putLong(offset + 31, value, BYTE_ORDER);
        return this;
    }


    public String toString()
    {
        if (null == buffer)
        {
            return "";
        }

        return appendTo(new StringBuilder()).toString();
    }

    public StringBuilder appendTo(final StringBuilder builder)
    {
        if (null == buffer)
        {
            return builder;
        }

        final NewOrderDecoder decoder = new NewOrderDecoder();
        decoder.wrap(buffer, offset, BLOCK_LENGTH, SCHEMA_VERSION);

        return decoder.appendTo(builder);
    }
}
