/* Generated SBE (Simple Binary Encoding) message codec. */
package hsmatch.sbe;

import org.agrona.MutableDirectBuffer;

@SuppressWarnings("all")
public final class BookDeltaEncoder
{
    public static final int BLOCK_LENGTH = 37;
    public static final int TEMPLATE_ID = 5;
    public static final int SCHEMA_ID = 1;
    public static final int SCHEMA_VERSION = 0;
    public static final String SEMANTIC_VERSION = "0.1";
    public static final java.nio.ByteOrder BYTE_ORDER = java.nio.ByteOrder.LITTLE_ENDIAN;

    private final BookDeltaEncoder parentMessage = this;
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

    public BookDeltaEncoder wrap(final MutableDirectBuffer buffer, final int offset)
    {
        if (buffer != this.buffer)
        {
            this.buffer = buffer;
        }
        this.offset = offset;
        limit(offset + BLOCK_LENGTH);

        return this;
    }

    public BookDeltaEncoder wrapAndApplyHeader(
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

    public static int eventSeqId()
    {
        return 1;
    }

    public static int eventSeqSinceVersion()
    {
        return 0;
    }

    public static int eventSeqEncodingOffset()
    {
        return 0;
    }

    public static int eventSeqEncodingLength()
    {
        return 8;
    }

    public static String eventSeqMetaAttribute(final MetaAttribute metaAttribute)
    {
        if (MetaAttribute.PRESENCE == metaAttribute)
        {
            return "required";
        }

        return "";
    }

    public static long eventSeqNullValue()
    {
        return 0xffffffffffffffffL;
    }

    public static long eventSeqMinValue()
    {
        return 0x0L;
    }

    public static long eventSeqMaxValue()
    {
        return 0xfffffffffffffffeL;
    }

    public BookDeltaEncoder eventSeq(final long value)
    {
        buffer.putLong(offset + 0, value, BYTE_ORDER);
        return this;
    }


    public static int sideId()
    {
        return 2;
    }

    public static int sideSinceVersion()
    {
        return 0;
    }

    public static int sideEncodingOffset()
    {
        return 8;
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

    public BookDeltaEncoder side(final Side value)
    {
        buffer.putByte(offset + 8, (byte)value.value());
        return this;
    }

    public static int priceId()
    {
        return 3;
    }

    public static int priceSinceVersion()
    {
        return 0;
    }

    public static int priceEncodingOffset()
    {
        return 9;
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

    public BookDeltaEncoder price(final long value)
    {
        buffer.putLong(offset + 9, value, BYTE_ORDER);
        return this;
    }


    public static int qtyId()
    {
        return 4;
    }

    public static int qtySinceVersion()
    {
        return 0;
    }

    public static int qtyEncodingOffset()
    {
        return 17;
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

    public BookDeltaEncoder qty(final long value)
    {
        buffer.putLong(offset + 17, value, BYTE_ORDER);
        return this;
    }


    public static int orderCountId()
    {
        return 5;
    }

    public static int orderCountSinceVersion()
    {
        return 0;
    }

    public static int orderCountEncodingOffset()
    {
        return 25;
    }

    public static int orderCountEncodingLength()
    {
        return 4;
    }

    public static String orderCountMetaAttribute(final MetaAttribute metaAttribute)
    {
        if (MetaAttribute.PRESENCE == metaAttribute)
        {
            return "required";
        }

        return "";
    }

    public static long orderCountNullValue()
    {
        return 4294967295L;
    }

    public static long orderCountMinValue()
    {
        return 0L;
    }

    public static long orderCountMaxValue()
    {
        return 4294967294L;
    }

    public BookDeltaEncoder orderCount(final long value)
    {
        buffer.putInt(offset + 25, (int)value, BYTE_ORDER);
        return this;
    }


    public static int tsNsId()
    {
        return 6;
    }

    public static int tsNsSinceVersion()
    {
        return 0;
    }

    public static int tsNsEncodingOffset()
    {
        return 29;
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

    public BookDeltaEncoder tsNs(final long value)
    {
        buffer.putLong(offset + 29, value, BYTE_ORDER);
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

        final BookDeltaDecoder decoder = new BookDeltaDecoder();
        decoder.wrap(buffer, offset, BLOCK_LENGTH, SCHEMA_VERSION);

        return decoder.appendTo(builder);
    }
}
