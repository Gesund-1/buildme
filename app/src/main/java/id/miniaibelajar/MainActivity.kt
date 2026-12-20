package id.miniaibelajar

import android.app.Activity
import android.os.Bundle
import android.graphics.Color
import android.graphics.Typeface
import android.view.Gravity
import android.view.View
import android.widget.*
import org.json.JSONArray
import org.json.JSONObject
import java.util.Locale

class MainActivity : Activity() {
    private val bg = Color.rgb(248,249,251)
    private val ink = Color.rgb(29,33,41)
    private val green = Color.rgb(16,126,105)
    private lateinit var root: LinearLayout
    private lateinit var content: LinearLayout
    private lateinit var prefs: android.content.SharedPreferences
    private val knowledge = mutableListOf<Pair<String,String>>()
    private val history = mutableListOf<String>()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        prefs = getSharedPreferences("mini_ai", MODE_PRIVATE)
        loadKnowledge()
        showHome()
    }

    private fun base(title: String, subtitle: String) {
        root = LinearLayout(this).apply { orientation=LinearLayout.VERTICAL; setBackgroundColor(bg) }
        val header = LinearLayout(this).apply {
            orientation=LinearLayout.VERTICAL; setPadding(20,18,20,14); setBackgroundColor(Color.WHITE)
        }
        header.addView(label(title,22,true,ink))
        header.addView(label(subtitle,12,false,Color.GRAY))
        root.addView(header)
        val scroll = ScrollView(this)
        content = LinearLayout(this).apply { orientation=LinearLayout.VERTICAL; setPadding(16,16,16,18) }
        scroll.addView(content)
        root.addView(scroll, LinearLayout.LayoutParams(-1,0,1f))
        setContentView(root)
    }
    private fun label(s:String, size:Int, bold:Boolean=false, color:Int=ink)=TextView(this).apply {
        text=s; textSize=size.toFloat(); setTextColor(color); if(bold) typeface=Typeface.DEFAULT_BOLD
    }
    private fun button(s:String, action:()->Unit)=Button(this).apply {
        text=s; isAllCaps=false; setOnClickListener{action()}
    }
    private fun card(title:String, desc:String, action:()->Unit) {
        val box=LinearLayout(this).apply {
            orientation=LinearLayout.VERTICAL; setPadding(16,14,16,14)
            setBackgroundColor(Color.WHITE); elevation=1.5f
        }
        box.addView(label(title,16,true))
        box.addView(label(desc,13,false,Color.DKGRAY))
        box.setOnClickListener{action()}
        val p=LinearLayout.LayoutParams(-1,-2); p.bottomMargin=10
        content.addView(box,p)
    }
    private fun showHome() {
        base("Mini AI Belajar","Asisten belajar offline • Bahasa Indonesia")
        content.addView(label("Halo! Mau belajar apa hari ini?",19,true))
        content.addView(label("Jawaban dibuat dari materi bawaan sederhana dan pengetahuan yang kamu tambahkan sendiri.",13,false,Color.GRAY))
        content.addView(button("Mulai chat"){showChat()})
        card("Materi belajar","Matematika, Informatika, Bahasa Indonesia, dan pengetahuan umum"){showSubjects()}
        card("Latih pengetahuan","Tambahkan pertanyaan dan jawaban agar AI bisa mencarinya saat offline."){showTraining()}
        card("Tentang kemampuan","Mode hemat memori • tanpa internet • data tersimpan di perangkat"){showAbout()}
        content.addView(label("Catatan: ini mesin pencari pengetahuan lokal, bukan LLM generatif.",12,false,Color.GRAY))
    }
    private fun showChat() {
        base("Chat belajar","Tanyakan materi atau cari dari pengetahuan tersimpan")
        val transcript=LinearLayout(this).apply{orientation=LinearLayout.VERTICAL}
        content.addView(transcript)
        val input=EditText(this).apply { hint="Tulis pertanyaanmu…"; minLines=2; setPadding(12,10,12,10); setBackgroundColor(Color.WHITE) }
        content.addView(input)
        content.addView(button("Kirim pertanyaan") {
            val q=input.text.toString().trim()
            if(q.isNotEmpty()){
                transcript.addView(label("Kamu: $q",14,true))
                val ans=answer(q)
                transcript.addView(label("Mini AI: $ans",14,false,green))
                transcript.addView(label(" ",6))
                history.add("Q: $q\nA: $ans")
                prefs.edit().putString("history",history.joinToString("\n---\n")).apply()
                input.setText("")
            }
        })
        content.addView(button("Kembali"){showHome()})
        val old=prefs.getString("history","") ?: ""
        if(old.isNotBlank()) transcript.addView(label("Riwayat tersimpan:\n$old",12,false,Color.GRAY))
    }
    private fun answer(q:String):String {
        val normalized=q.lowercase(Locale.ROOT)
        val best=knowledge.map { it to similarity(normalized,it.first.lowercase(Locale.ROOT)) }.maxByOrNull{it.second}
        if(best!=null && best.second>=0.18) return best.first.second
        return when {
            normalized.contains("spldv") -> "SPLDV adalah sistem persamaan linear dua variabel. Cara umum menyelesaikannya: eliminasi, substitusi, atau grafik. Tambahkan contoh soal dan jawaban melalui menu Latih pengetahuan."
            normalized.contains("implikasi") -> "Implikasi adalah pernyataan 'jika p maka q', ditulis p → q. Implikasi bernilai salah hanya saat p benar dan q salah."
            normalized.contains("negasi") -> "Negasi adalah ingkaran suatu pernyataan. Jika p benar, negasi p (¬p) salah, dan sebaliknya."
            normalized.contains("pecahan") -> "Untuk menjumlahkan pecahan, samakan penyebut terlebih dahulu, lalu jumlahkan pembilangnya."
            else -> "Aku belum punya materi yang cocok. Buka menu 'Latih pengetahuan' lalu tambahkan pertanyaan beserta jawaban. Setelah disimpan, aku bisa menemukannya secara offline."
        }
    }
    private fun similarity(a:String,b:String):Double {
        val stop=setOf("apa","yang","adalah","dan","di","ke","cara","jelaskan","bagaimana","untuk")
        val x=a.split(Regex("[^\\p{L}\\p{N}]+")).filter{it.length>2 && it !in stop}.toSet()
        val y=b.split(Regex("[^\\p{L}\\p{N}]+")).filter{it.length>2 && it !in stop}.toSet()
        if(x.isEmpty()||y.isEmpty()) return 0.0
        return x.intersect(y).size.toDouble()/x.union(y).size
    }
    private fun showTraining() {
        base("Latih pengetahuan","Training ringan: simpan pasangan pertanyaan dan jawaban")
        content.addView(label("Ini bukan fine-tuning bobot model. Materi disimpan lokal dan dipakai sebagai sumber jawaban.",13,false,Color.GRAY))
        val question=EditText(this).apply{hint="Pertanyaan / kata kunci";setSingleLine(false)}
        val response=EditText(this).apply{hint="Jawaban / penjelasan";minLines=4;gravity=Gravity.TOP}
        content.addView(question); content.addView(response)
        content.addView(button("Simpan materi") {
            val q=question.text.toString().trim(); val a=response.text.toString().trim()
            if(q.isEmpty()||a.isEmpty()) { toast("Isi pertanyaan dan jawaban dulu") }
            else { knowledge.add(q to a); saveKnowledge(); question.setText(""); response.setText(""); toast("Materi disimpan offline") ; showTraining() }
        })
        content.addView(label("Materi tersimpan: ${knowledge.size}",14,true))
        knowledge.forEachIndexed { i,p ->
            card(p.first,p.second) {
                knowledge.removeAt(i); saveKnowledge(); showTraining()
            }
        }
        content.addView(label("Ketuk materi untuk menghapusnya.",11,false,Color.GRAY))
        content.addView(button("Kembali"){showHome()})
    }
    private fun showSubjects() {
        base("Materi belajar","Pilih topik untuk memulai")
        val topics=listOf(
            "Matematika — SPLDV" to "SPLDV adalah sistem persamaan linear dua variabel. Metode: eliminasi, substitusi, dan grafik.",
            "Informatika — Implikasi" to "Implikasi p → q dibaca jika p maka q. Salah hanya ketika p benar dan q salah.",
            "Informatika — Negasi" to "Negasi ¬p membalik nilai kebenaran pernyataan p.",
            "Bahasa Indonesia — Ide pokok" to "Ide pokok adalah gagasan utama yang menjadi dasar pengembangan paragraf."
        )
        topics.forEach{(q,a)->card(q,a){knowledge.add(q to a);saveKnowledge();toast("Topik ditambahkan ke pengetahuan")}}
        content.addView(button("Kembali"){showHome()})
    }
    private fun showAbout() {
        base("Tentang Mini AI","Mode offline untuk perangkat dengan sumber daya terbatas")
        listOf("Tidak memakai internet atau API cloud.","Tidak mengunduh model AI besar.","Jawaban dicari dari materi lokal dengan pencocokan kata.","RAM 200 MB: desain ini menghindari pemuatan LLM.","ARM32: APK universal tanpa library native AI; berjalan sebagai aplikasi Android biasa.").forEach{content.addView(label("• $it",14))}
        content.addView(button("Kembali"){showHome()})
    }
    private fun saveKnowledge(){
        val arr=JSONArray(); knowledge.forEach{(q,a)->arr.put(JSONObject().put("q",q).put("a",a))}
        prefs.edit().putString("knowledge",arr.toString()).apply()
    }
    private fun loadKnowledge(){
        try{val arr=JSONArray(prefs.getString("knowledge","[]"));for(i in 0 until arr.length()){val o=arr.getJSONObject(i);knowledge.add(o.getString("q") to o.getString("a"))}}catch(_:Exception){}
    }
    private fun toast(s:String)=Toast.makeText(this,s,Toast.LENGTH_SHORT).show()
}
