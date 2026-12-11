package com.zyperos.installer

import java.util.concurrent.atomic.AtomicBoolean

/**
 * The writer's state, in this process: WorkerService says when a write starts and ends, and
 * nothing outside the app can say it. While it is busy, no image is deleted and no other image is
 * handed to it (Preparer.clean, ZyperHomeActivity).
 */
object Writes {
    val busy = AtomicBoolean(false)
}
