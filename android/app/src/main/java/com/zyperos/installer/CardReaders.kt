package com.zyperos.installer

import android.content.Context
import android.hardware.usb.UsbManager
import com.zyperos.installer.core.CardProbe
import com.zyperos.installer.core.InstallerData
import com.zyperos.installer.core.Inquiry
import com.zyperos.installer.core.StockTree
import eu.depau.etchdroid.R
import eu.depau.etchdroid.massstorage.EtchDroidUsbMassStorageDevice.Companion.massStorageDevices
import eu.depau.etchdroid.massstorage.UsbMassStorageDeviceDescriptor
import eu.depau.etchdroid.massstorage.setUpLibUSB
import eu.depau.etchdroid.utils.exception.NoMediumException
import java.nio.ByteBuffer

/**
 * The USB card readers plugged into the phone, the Card step's list, and what the card in one has.
 * The desktop installer lists the computer's removable disks and reads each one's labels
 * (cards.rs); a phone sees a card only through its reader, and only once the player lets the app
 * use the reader. Then the card's table and its partitions' labels are read (CardProbe), and the
 * reader is let go at once for the writer, which claims it itself.
 */
object CardReaders {
    /** The mass-storage readers plugged in now: one each, its first storage interface */
    fun list(context: Context): List<UsbMassStorageDeviceDescriptor> {
        val usb = context.getSystemService(Context.USB_SERVICE) as UsbManager
        return usb.deviceList.values.mapNotNull { it.massStorageDevices.firstOrNull() }.sortedBy { it.usbDevice.deviceName }
    }

    /** The reader's own name, as it gives it: its maker's and its product's */
    fun nameOf(d: UsbMassStorageDeviceDescriptor): String {
        val u = d.usbDevice
        val name = listOfNotNull(u.manufacturerName, u.productName).filter { it.isNotBlank() }.joinToString(" ")
        return name.ifBlank { "USB " + d.vidpid }
    }

    /**
     * What the card in reader [d] has. A ZyperOS handheld's Flash Drive is known by what it says it
     * is (its SCSI inquiry, FlashDrive) before anything else, as the writer refuses it
     */
    fun read(context: Context, d: UsbMassStorageDeviceDescriptor, data: InstallerData): CardInfo {
        setUpLibUSB()
        if (Inquiry.isFlashDrive(FlashDrive.vendorOf(context, d), data)) return CardInfo(size = 0, flashDrive = true)
        return withCard(context, d) { disk ->
            val labels = data.handhelds.filter { !it.carried() }.map { it.bootLabel }
            val card = CardProbe.read(disk, labels)
            val system = card.system?.let { data.byBootLabel(it)?.id }
            // A handheld its system's image carries that the card's own file names (the Brick Pro on a
            // Brick card): the card is that one's, so it is picked for it and an update keeps its line
            val device = CardProbe.carriedOf(disk, card, data, system) ?: system
            // A handheld with screen panels: the one its card's boot file picks, which an update keeps
            val panel = CardProbe.panelOf(disk, card, data.panels(system))
            // A handheld with boards: the lines its card's own boot file has, which an update keeps
            val boardLines = if (system != null && data.handheld(system)?.boards == true) CardProbe.boardLinesOf(disk, card, data.r36s) else null
            CardInfo(disk.size(), device, card.started, card.label, panel = panel, boardLines = boardLines, id = CardProbe.idOf(disk))
        }
    }

    /** The board of the stock card in reader [d], from its own device tree (StockTree), and the card's id: only read */
    fun stock(context: Context, d: UsbMassStorageDeviceDescriptor, data: InstallerData): Pair<StockTree.Found, Long> {
        setUpLibUSB()
        return withCard(context, d) { StockTree.onCard(it, data.r36s.stock) to CardProbe.idOf(it) }
    }

    /** The card in reader [d], its bytes read by [f], and the reader let go of */
    private fun <T> withCard(context: Context, d: UsbMassStorageDeviceDescriptor, f: (CardProbe.Disk) -> T): T {
        val dev = d.buildDevice(context)
        try {
            dev.init()
            val block = dev.blockDevices.onlyCard()
            val bs = block.blockSize
            val total = block.blocks * bs.toLong()
            val disk = object : CardProbe.Disk {
                override fun read(offset: Long, length: Int): ByteArray {
                    val first = offset / bs
                    val skip = (offset % bs).toInt()
                    val blocks = (skip + length + bs - 1) / bs
                    val buffer = ByteBuffer.allocate(blocks * bs)
                    block.read(first, buffer)
                    return buffer.array().copyOfRange(skip, skip + length)
                }

                override fun size(): Long = total
            }
            return f(disk)
        } finally {
            dev.close()
        }
    }

    /** Why a card couldn't be read, for its row */
    fun why(e: Exception): Words = when (e) {
        is NoMediumException -> Res(R.string.zy_card_none)
        is SeveralCardsException -> Res(R.string.zy_card_several)
        else -> Res(R.string.zy_card_unreadable, e.message ?: e.javaClass.simpleName)
    }
}
