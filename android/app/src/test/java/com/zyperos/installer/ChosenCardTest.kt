package com.zyperos.installer

import com.zyperos.installer.core.CardProbe
import com.zyperos.installer.core.UpdatePlanner
import eu.depau.etchdroid.utils.exception.NoMediumException
import me.jahnen.libaums.core.driver.BlockDeviceDriver
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertSame
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.nio.ByteBuffer

/** The writer's card: nothing is written to one that isn't the player's own */
class ChosenCardTest {
    /** A reader whose card can be changed under the writer */
    private class Slot(var card: ByteArray) : BlockDeviceDriver {
        override val blockSize = 512
        override val blocks get() = (card.size / 512).toLong()
        override fun init() = Unit
        override fun read(deviceOffset: Long, buffer: ByteBuffer) {
            buffer.put(card, (deviceOffset * 512).toInt(), buffer.remaining())
        }

        override fun write(deviceOffset: Long, buffer: ByteBuffer) {
            buffer.get(card, (deviceOffset * 512).toInt(), buffer.remaining())
        }
    }

    private fun card(fill: Int) = ByteArray(64 * 512) { fill.toByte() }
    private fun sector() = ByteBuffer.wrap(ByteArray(512) { 9 })
    private val noImage: (Int) -> ByteArray = { error("the image is read only for an install that goes on") }

    private fun handed(card: ByteArray, action: Action = Action.FRESH): Handed {
        val disk = object : CardProbe.Disk {
            override fun read(offset: Long, length: Int) = card.copyOfRange(offset.toInt(), offset.toInt() + length)
            override fun size() = card.size.toLong()
        }
        val plan = Plan(
            cardName = Res(0), cardSize = card.size.toLong(), device = "pixel2",
            deviceName = "GKD Pixel 2", action = action, local = false, board = null,
            motor = false, writes = null, systemsOff = emptyList(), closed = false,
        )
        return Handed(plan, emptyList(), CardProbe.idOf(disk), card.size.toLong())
    }

    @Test
    fun aCardChangedAfterTheChoiceIsNotWritten() {
        val slot = Slot(card(1))
        val handed = handed(slot.card)
        val open = ChosenCard(slot)
        slot.card = card(2)
        assertThrows(AnotherCardException::class.java) { open.check(handed, noImage) }
        // Even a writer that went on finds the card shut
        assertThrows(AnotherCardException::class.java) { open.write(0, sector()) }
        assertArrayEquals(card(2), slot.card)
        assertFalse(handed.started)
    }

    /** A reader's one card is used in either slot, and none with a card in both */
    @Test
    fun aReaderWithTwoCardsHasNone() {
        val card = Slot(card(1))
        assertSame(card, mapOf(1 to card).onlyCard())
        assertThrows(SeveralCardsException::class.java) { mapOf(0 to Slot(card(2)), 1 to card).onlyCard() }
        assertThrows(NoMediumException::class.java) { emptyMap<Int, BlockDeviceDriver>().onlyCard() }
    }

    @Test
    fun nothingIsWrittenBeforeTheCheck() {
        val slot = Slot(card(1))
        val open = ChosenCard(slot)
        assertThrows(AnotherCardException::class.java) { open.write(0, sector()) }
        assertThrows(AnotherCardException::class.java) { open.check(null, noImage) }
        assertArrayEquals(card(1), slot.card)
        val handed = handed(slot.card)
        open.check(handed, noImage)
        assertTrue(handed.started)
        open.write(1, sector())
        assertTrue(slot.card[512] == 9.toByte() && slot.card[511] == 1.toByte())
    }

    /** After the reader dropped, the card has the image's table: an install goes on, an update doesn't */
    @Test
    fun anInstallGoesOnWithTheImagesTable() {
        val before = card(1)
        val image: (Int) -> ByteArray = { card(3).copyOf(it) }
        val again = Slot(card(1).also { image(UpdatePlanner.HEAD).copyInto(it) })
        assertThrows(AnotherCardException::class.java) { ChosenCard(again).check(handed(before), noImage) }
        ChosenCard(again).check(handed(before).also { it.started = true }, image)
        val update = handed(before, Action.UPDATE).also { it.started = true }
        assertThrows(AnotherCardException::class.java) { ChosenCard(again).check(update, noImage) }
    }
}
