package com.myvault

import android.app.*
import android.content.*
import android.os.Build
import java.text.SimpleDateFormat
import java.util.Locale
import org.json.*

class Reminder : BroadcastReceiver() {
    override fun onReceive(c: Context, i: Intent) {
        val title = i.getStringExtra("t")
        if (title == null) { sync(c); return }   // setelah HP restart / app diupdate
        val nm = c.getSystemService(NotificationManager::class.java)
        if (Build.VERSION.SDK_INT >= 26)
            nm.createNotificationChannel(NotificationChannel("agenda", "Pengingat agenda", NotificationManager.IMPORTANCE_HIGH))
        @Suppress("DEPRECATION")
        val b = if (Build.VERSION.SDK_INT >= 26) Notification.Builder(c, "agenda") else Notification.Builder(c)
        val open = PendingIntent.getActivity(c, 0, Intent(c, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
        nm.notify(i.getIntExtra("id", 0), b.setSmallIcon(R.drawable.ic_logo).setContentTitle(title)
            .setContentText(i.getStringExtra("x")).setContentIntent(open).setAutoCancel(true).build())
    }

    companion object {
        fun sync(c: Context) {
            val prefs = c.getSharedPreferences("vault", Context.MODE_PRIVATE)
            val am = c.getSystemService(AlarmManager::class.java)
            fun pending(id: Int, i: Intent) =
                PendingIntent.getBroadcast(c, id, i, PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
            prefs.getStringSet("alarms", emptySet())!!.forEach { am.cancel(pending(it.toInt(), Intent(c, Reminder::class.java))) }
            val set = mutableSetOf<String>()
            val list = JSONObject(prefs.getString("db", "{}")!!).optJSONArray("ag") ?: JSONArray()
            val fmt = SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.US)
            for (k in 0 until list.length()) {
                val o = list.getJSONObject(k)
                val before = o.optString("r", "-1").toIntOrNull() ?: -1
                if (before < 0) continue
                val time = runCatching { fmt.parse(o.getString("d") + " " + o.getString("h"))!!.time }.getOrNull() ?: continue
                val at = time - before * 60000L
                if (at <= System.currentTimeMillis()) continue
                val id = o.optString("id").toIntOrNull() ?: continue
                val p = pending(id, Intent(c, Reminder::class.java).putExtra("id", id)
                    .putExtra("t", o.getString("t")).putExtra("x", o.getString("h") + "  " + o.optString("n")))
                if (Build.VERSION.SDK_INT < 31 || am.canScheduleExactAlarms()) am.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, at, p)
                else am.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, at, p)
                set.add("$id")
            }
            prefs.edit().putStringSet("alarms", set).apply()
        }
    }
}
