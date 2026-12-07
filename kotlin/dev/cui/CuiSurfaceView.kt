package dev.cui

import android.content.Context
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView

/**
 * Drop-in Kotlin SurfaceView backed by C++ cui_compose + GLES3.
 * Load your native library (e.g. System.loadLibrary("my_cui")) and drop CuiSurfaceView into any Activity or Compose AndroidView.
 */
class CuiSurfaceView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null
) : SurfaceView(context, attrs), SurfaceHolder.Callback {

    private var nativeHandle: Long = 0L

    init {
        holder.addCallback(this)
        isFocusable = true
        isFocusableInTouchMode = true
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        val density = resources.displayMetrics.density
        nativeHandle = nativeCreate(holder.surface, density)
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        if (nativeHandle != 0L) {
            nativeResize(nativeHandle, width, height)
        }
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        if (nativeHandle != 0L) {
            nativeDestroy(nativeHandle)
            nativeHandle = 0L
        }
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (nativeHandle == 0L) return false
        val density = resources.displayMetrics.density
        val x = event.x / density
        val y = event.y / density
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> nativeTouch(nativeHandle, 1, x, y)
            MotionEvent.ACTION_MOVE -> nativeTouch(nativeHandle, 2, x, y)
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP, MotionEvent.ACTION_CANCEL -> nativeTouch(nativeHandle, 0, x, y)
        }
        return true
    }

    fun loadCss(css: String) {
        if (nativeHandle != 0L) nativeLoadCss(nativeHandle, css)
    }

    private external fun nativeCreate(surface: Surface, density: Float): Long
    private external fun nativeResize(handle: Long, w: Int, h: Int)
    private external fun nativeDestroy(handle: Long)
    private external fun nativeTouch(handle: Long, action: Int, x: Float, y: Float)
    private external fun nativeLoadCss(handle: Long, css: String)
}
