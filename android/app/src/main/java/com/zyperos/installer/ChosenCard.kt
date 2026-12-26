package com.zyperos.installer

import android.content.Context
import com.zyperos.installer.core.CardProbe
import com.zyperos.installer.core.UpdatePlanner
import com.zyperos.installer.core.WriteGuard
import eu.depau.etchdroid.R
import eu.depau.etchdroid.utils.exception.NoMediumException
import eu.depau.etchdroid.utils.exception.base.FatalException
import kotlinx.parcelize.Parcelize
import me.jahnen.libaums.core.driver.BlockDeviceDriver
import java.nio.ByteBuffer

/**
 * The one card of a reader's slots, each a number with the card in it. With two in, none is taken:
 * the player sees one row for the reader, and could mean the other card
 */
fun Map<Int, BlockDeviceDriver>.onlyCard(): BlockDeviceDriver = when (size) {
    0 -> throw NoMediumException()
    1 -> values.single()
    else -> throw SeveralCardsException()
}

/** More than one card in the reader: nothing was written */
@Parcelize
class SeveralCardsException : FatalException("Several cards in the reader") {
    override fun getUiMessage(context: Context): String = context.getString(R.string.zy_card_several)
}

/**
 * The card open in the reader, as the writer has it: it takes no write before [check] has found it
 * to be the one the player chose. The one in the reader may be another by now, the stock card that
 * was read among them
 */
class ChosenCard(private val card: BlockDeviceDriver) : BlockDeviceDriver by card {
    private var chosen = false

    /**
     * Throws [AnotherCardException] when the card isn't the one of [handed]. [imageHead] reads the
     * image's first bytes, for an install going on after its reader dropped
     */
    fun check(handed: Handed?, imageHead: (Int) -> ByteArray) {
        val resumed = handed?.started == true && handed.plan.action == Action.FRESH
        val head = if (resumed) imageHead(UpdatePlanner.HEAD) else null
        if (handed == null || !WriteGuard.allows(Bytes(), handed.card, handed.cardSize, resumed, head)) {
            throw AnotherCardException()
        }
        chosen = true
        handed.started = true
    }

    override fun write(deviceOffset: Long, buffer: ByteBuffer) {
        if (!chosen) throw AnotherCardException()
        card.write(deviceOffset, buffer)
    }

    /** [length] bytes of the card starting at [byteOffset] (whole blocks are read, then cut) */
    fun bytes(byteOffset: Long, length: Int): ByteArray {
        val bs = blockSize
        val skip = (byteOffset % bs).toInt()
        val blocks = (skip + length + bs - 1) / bs
        val buffer = ByteBuffer.allocate(blocks * bs)
        read(byteOffset / bs, buffer)
        return buffer.array().copyOfRange(skip, skip + length)
    }

    private inner class Bytes : CardProbe.Disk {
        override fun read(offset: Long, length: Int): ByteArray = bytes(offset, length)
        override fun size(): Long = blocks * blockSize.toLong()
    }
}
