package com.zyperos.installer

import com.zyperos.installer.core.InstallerData
import eu.depau.etchdroid.R
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/**
 * The pages' rules, as the desktop installer's app.js has them: which step shows when, what
 * keeps Next off, the defaults, and what a card's row says
 */
class PagesTest {
    private val data: InstallerData = run {
        var d: File? = File(System.getProperty("user.dir")!!).absoluteFile
        while (d != null && !File(d, "config/handhelds").isFile) d = d.parentFile
        InstallerData.parse(File(d, "android/app/src/main/assets/installer-data.json").readText())
    }
    private val pages = Pages(data)

    private fun reader(key: String = "r1", card: CardInfo? = null, allowed: Boolean = card != null) =
        Reader(key = key, name = "USB3.0 CRW-SD", allowed = allowed, card = card)

    private val pixel2Card = CardInfo(31_914_983_424, device = "pixel2", started = true, label = "ZYPEROS")
    private val blank = CardInfo(15_931_539_456, label = "NO NAME")

    /** The player on [step], with [device] chosen and the reader [r] chosen */
    private fun at(step: Step, device: String = "pixel2", r: Reader = reader(card = pixel2Card)): UiState {
        val s = pages.setDevice(UiState(), device)
        return pages.cardChanged(pages.readersChanged(s, listOf(r))).copy(step = step, reached = step.ordinal)
    }

    @Test
    fun theStepsInTheDesktopsOrderEachWhenItApplies() {
        val update = at(Step.ACTION)
        assertEquals(listOf(Step.DEVICE, Step.CARD, Step.ACTION, Step.SOURCE, Step.EXTRAS, Step.REVIEW), pages.flow(update))
        // An erase sets the home's systems up; the R36S's board is picked
        val fresh = at(Step.ACTION, "r36s", reader(card = blank)).copy(action = Action.FRESH)
        assertEquals(
            listOf(Step.DEVICE, Step.CARD, Step.ACTION, Step.BOARD, Step.SOURCE, Step.EXTRAS, Step.SYSTEMS, Step.REVIEW),
            pages.flow(fresh),
        )
    }

    @Test
    fun updateIsTheDefaultWhereTheCardCanTakeIt() {
        assertEquals(Action.UPDATE, at(Step.CARD).action)
        // No ZyperOS on it: nothing until the player chooses; never Erase by itself
        val none = at(Step.CARD, r = reader(card = blank))
        assertNull(none.action)
        assertEquals(Res(R.string.zy_update_none), pages.updateBlocked(none, pages.selected(none)))
        // A card for another handheld says which
        val other = at(Step.CARD, "r36s")
        assertNull(other.action)
        assertEquals(Res(R.string.zy_card_other, "GKD Pixel 2"), pages.updateBlocked(other, pages.selected(other)))
        // The Brick Pro's card is the Brick's system
        val brick = CardInfo(63_864_569_856, device = "brick", label = "ZYPEROS")
        assertEquals(Action.UPDATE, at(Step.CARD, "brickpro", reader(card = brick)).action)
    }

    @Test
    fun anActionTheCardCanNoLongerTakeIsChosenAgain() {
        val s = at(Step.ACTION)
        assertEquals(Action.UPDATE, s.action)
        val swapped = pages.settle(s.copy(readers = listOf(reader(card = blank))))
        assertNull(swapped.action)
    }

    @Test
    fun theOnlyReaderIsChosenUpToTheCardStep() {
        val s = pages.setDevice(UiState(), "pixel2")
        assertEquals("r1", pages.readersChanged(s, listOf(reader())).cardKey)
        assertNull(pages.readersChanged(s, listOf(reader("a"), reader("b"))).cardKey)
        // One the app keeps since its last write is not
        assertNull(pages.readersChanged(s, listOf(reader().copy(held = true))).cardKey)
        // Past the Card step the one chosen stays chosen while it is unplugged
        val past = at(Step.SOURCE)
        val out = pages.readersChanged(past, emptyList())
        assertEquals("r1", out.cardKey)
        assertEquals(Note(Res(R.string.zy_card_gone), true), pages.problem(out, Step.CARD))
        val stop = pages.blocker(out)!!
        assertEquals(Step.CARD, stop.second)
        assertTrue(stop.first.warn)
    }

    @Test
    fun nextWaitsForTheStepAndEveryOneBeforeIt() {
        val s = pages.setDevice(UiState(), "pixel2").copy(step = Step.CARD)
        assertEquals(Note(Res(R.string.zy_need_reader)), pages.problem(s, Step.CARD))
        assertEquals(Step.CARD, pages.next(s).step)
        // A reader not allowed yet, then not read yet
        val r = pages.readersChanged(s, listOf(reader(allowed = false)))
        assertEquals(Note(Res(R.string.zy_card_asking)), pages.problem(r, Step.CARD))
        val denied = r.copy(readers = listOf(reader(allowed = false).copy(asked = true)))
        assertTrue(pages.problem(denied, Step.CARD)!!.warn)
        val read = at(Step.CARD)
        assertEquals(Step.ACTION, pages.next(read).step)
        assertEquals(Step.CARD, pages.back(pages.next(read)).step)
    }

    @Test
    fun theSourceStepSaysWhatIsMissing() {
        val s = at(Step.SOURCE)
        assertEquals(Note(Res(R.string.zy_looking)), pages.problem(s, Step.SOURCE))
        val rel = ReleaseInfo("1.1.1", setOf("brick"), Release("v1.1.1", emptyList()))
        assertTrue(pages.problem(s.copy(release = rel), Step.SOURCE)!!.warn)
        assertNull(pages.problem(s.copy(release = rel.copy(devices = setOf("pixel2"))), Step.SOURCE))
        // An image file for another handheld
        val img = ImageInfo("ZyperOS-v1.1.1-r36s.img", "r36s", 1_090_519_040, SourceRef.Plain("content://x", 1))
        val file = s.copy(source = Source.FILE, image = img)
        assertEquals(Res(R.string.zy_image_other, img.name, "R36S", "GKD Pixel 2"), pages.problem(file, Step.SOURCE)!!.text)
        // The Brick's image is the Brick Pro's
        val brickImg = img.copy(device = "brick")
        assertTrue(pages.imageFor(brickImg, "brickpro"))
        assertFalse(pages.imageFor(brickImg, "smartpro"))
    }

    @Test
    fun anEraseNeedsItsBoxTickedForThisCard() {
        val s = at(Step.REVIEW).copy(action = Action.FRESH)
        assertEquals(Note(Res(R.string.zy_need_tick)), pages.problem(s, Step.REVIEW))
        val ticked = s.copy(eraseFor = pages.eraseKey(pages.selected(s)))
        assertNull(pages.problem(ticked, Step.REVIEW))
        // Another card in the reader: ticked again
        val other = ticked.copy(readers = listOf(reader(card = pixel2Card.copy(size = 63_864_569_856))))
        assertEquals(Note(Res(R.string.zy_need_tick)), pages.problem(other, Step.REVIEW))
        // An update has no box
        assertNull(pages.problem(at(Step.REVIEW), Step.REVIEW))
    }

    @Test
    fun theHomesSystemsAndThePlan() {
        val s = at(Step.SYSTEMS).copy(action = Action.FRESH)
        val all = pages.systemsFor("pixel2")
        assertTrue(all.any { it.tag == "PRT" })
        val none = s.copy(systemsOff = all.map { it.tag }.toSet())
        assertEquals(Note(Res(R.string.zy_need_system)), pages.problem(none, Step.SYSTEMS))
        val some = s.copy(systemsOff = setOf("N64", "PSP"))
        assertEquals(listOf("N64", "PSP"), pages.plan(some)!!.systemsOff)
        // Only an erase writes them
        assertEquals(emptyList<String>(), pages.plan(some.copy(action = Action.UPDATE))!!.systemsOff)
        // The R36S's Not sure writes no board
        val r36s = at(Step.BOARD, "r36s", reader(card = blank)).copy(action = Action.FRESH)
        assertNull(pages.plan(r36s)!!.board)
        assertEquals("v21", pages.plan(r36s.copy(board = "v21"))!!.board!!.id)
    }

    @Test
    fun aCardsRowSaysWhatIsOnIt() {
        val fresh = reader(card = CardInfo(31_914_983_424, device = "r36s", started = false))
        assertEquals(Res(R.string.zy_card_new, "R36S"), pages.cardName(fresh))
        assertEquals(
            Joined(listOf(Res(R.string.zy_card_zyperos, "R36S"), Res(R.string.zy_card_not_started), Raw("USB3.0 CRW-SD"))),
            pages.describe(fresh).first,
        )
        assertEquals(Raw("ZYPEROS"), pages.cardName(reader(card = pixel2Card)))
        // A large disk is said to be one, in warning's color
        assertTrue(pages.describe(reader(card = blank.copy(size = 512_000_000_000))).second)
        // A handheld's Flash Drive is shown, never chosen
        val drive = reader(card = CardInfo(0, flashDrive = true))
        assertFalse(pages.choosable(drive))
        assertEquals(Res(R.string.zy_flash_drive) to true, pages.describe(drive))
    }
}
