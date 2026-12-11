package eu.depau.etchdroid.ui

import android.content.Intent
import android.content.IntentFilter
import android.hardware.usb.UsbManager
import android.net.Uri
import android.os.Bundle
import android.util.Log
import androidx.activity.compose.setContent
import androidx.activity.viewModels
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Text
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.res.vectorResource
import androidx.compose.ui.text.font.FontStyle
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import eu.depau.etchdroid.AppSettings
import eu.depau.etchdroid.R
import eu.depau.etchdroid.getConfirmOperationActivityIntent
import eu.depau.etchdroid.massstorage.IUsbMassStorageDeviceDescriptor
import eu.depau.etchdroid.massstorage.UsbMassStorageDeviceDescriptor
import eu.depau.etchdroid.ui.composables.MainView
import eu.depau.etchdroid.ui.composables.appiumTag
import eu.depau.etchdroid.utils.broadcastReceiver
import eu.depau.etchdroid.utils.ktexts.isAccessible
import eu.depau.etchdroid.utils.ktexts.toast
import eu.depau.etchdroid.utils.ktexts.usbDevice

private const val TAG = "MainActivity"

/**
 * Which card reader the image goes to: the installer's home hands its image here, and the
 * reader picked goes on to the check before the write. One reader plugged in is picked as it is;
 * with none, the sheet waits for one. Not reachable from other apps: the installer writes only
 * the images it prepared.
 */
class MainActivity : ActivityBase() {
    private val mViewModel: MainActivityViewModel by viewModels()

    private val mUsbDevicesReceiver = broadcastReceiver { intent ->
        val device = intent.usbDevice
        if (device == null) {
            Log.w(TAG, "Received USB broadcast without device: $intent")
            return@broadcastReceiver
        }
        when (intent.action) {
            UsbManager.ACTION_USB_DEVICE_ATTACHED -> mViewModel.usbDeviceAttached(device)
            UsbManager.ACTION_USB_DEVICE_DETACHED -> mViewModel.usbDeviceDetached(device)
            else -> Log.w(TAG, "Received unknown broadcast: ${intent.action}")
        }
    }

    private fun registerUsbReceiver() {
        // The system's broadcasts only: no other app can add a reader to the list
        val filter = IntentFilter(UsbManager.ACTION_USB_DEVICE_ATTACHED).apply {
            addAction(UsbManager.ACTION_USB_DEVICE_DETACHED)
        }
        ContextCompat.registerReceiver(this, mUsbDevicesReceiver, filter, ContextCompat.RECEIVER_NOT_EXPORTED)
        val usbManager = getSystemService(USB_SERVICE) as UsbManager
        mViewModel.replaceUsbDevices(usbManager.deviceList.values)
    }

    private fun launchConfirmationActivity(selectedDevice: UsbMassStorageDeviceDescriptor, openedImage: Uri) {
        startActivity(
            getConfirmOperationActivityIntent(openedImage, selectedDevice, this, ConfirmOperationActivity::class.java)
        )
        finish()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        AppSettings(this).apply {
            addListener(mViewModel)
            mViewModel.refreshSettings(this)
        }

        val image = intent.data
        if (intent.action != Intent.ACTION_VIEW || image == null || !image.isAccessible(this)) {
            toast(getString(R.string.could_not_open_the_source_file))
            finish()
            return
        }
        mViewModel.setOpenedImage(image)

        setContent {
            MainView(mViewModel) {
                val uiState by mViewModel.state.collectAsState()
                val devices = uiState.massStorageDevices
                LaunchedEffect(devices) {
                    if (devices.size == 1) launchConfirmationActivity(devices.first(), image)
                }
                UsbDevicePickerBottomSheet(
                    onDismissRequest = { finish() },
                    selectDevice = { launchConfirmationActivity(it as UsbMassStorageDeviceDescriptor, image) },
                    availableDevices = { uiState.massStorageDevices },
                )
            }
        }
    }

    override fun onStart() {
        super.onStart()
        registerUsbReceiver()
    }

    override fun onStop() {
        super.onStop()
        unregisterReceiver(mUsbDevicesReceiver)
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun UsbDevicePickerBottomSheet(
    onDismissRequest: () -> Unit,
    selectDevice: (IUsbMassStorageDeviceDescriptor) -> Unit,
    availableDevices: () -> Set<IUsbMassStorageDeviceDescriptor>,
    skipHalfExpanded: Boolean = true,
) {
    val bottomSheetState = rememberModalBottomSheetState(skipPartiallyExpanded = skipHalfExpanded)
    val anyDeviceAvailable by remember(availableDevices) {
        derivedStateOf { availableDevices().isNotEmpty() }
    }

    ModalBottomSheet(
        onDismissRequest = onDismissRequest,
        sheetState = bottomSheetState,
    ) {
        Text(
            text = stringResource(if (anyDeviceAvailable) R.string.select_a_usb_drive else R.string.connect_a_usb_drive),
            style = MaterialTheme.typography.titleLarge, textAlign = TextAlign.Center,
            modifier = Modifier
                .padding(32.dp, 0.dp, 32.dp, 16.dp)
                .fillMaxWidth()
        )
        if (anyDeviceAvailable) {
            LazyColumn(modifier = Modifier.fillMaxWidth()) {
                items(availableDevices().toList()) { device ->
                    ListItem(
                        modifier = Modifier
                            .appiumTag("usbDeviceListItem")
                            .clickable { selectDevice(device) },
                        headlineContent = { Text(device.name) },
                        supportingContent = { Text(device.vidpid, fontStyle = FontStyle.Italic) },
                        leadingContent = {
                            Icon(
                                imageVector = ImageVector.vectorResource(id = R.drawable.ic_usb_stick),
                                contentDescription = null
                            )
                        },
                    )
                }
            }
        } else {
            Icon(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(48.dp)
                    .height(128.dp),
                imageVector = ImageVector.vectorResource(id = R.drawable.ic_usb_stick_search),
                contentDescription = stringResource(R.string.looking_for_usb_drives),
                tint = MaterialTheme.colorScheme.onSurfaceVariant
            )
        }

        LinearProgressIndicator(
            modifier = Modifier
                .fillMaxWidth()
                .padding(0.dp, 24.dp, 0.dp, 0.dp),
        )
    }
}
