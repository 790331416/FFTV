package com.ffvideo.fftv

import android.content.Context
import android.database.Cursor
import android.database.sqlite.SQLiteDatabase
import android.net.Uri
import androidx.media3.common.C
import androidx.media3.common.util.UnstableApi
import androidx.media3.datasource.BaseDataSource
import androidx.media3.datasource.DataSpec
import java.io.File
import java.io.IOException
import java.io.RandomAccessFile

// 只有原应用的同签名升级包能读取这个私有目录。
internal class OriginalLibrary(private val context: Context) {
    private val root = File(context.filesDir,"episode_downloads")
    private val database = context.getDatabasePath("exoplayer_internal.db")
    private val table: String? by lazy {
        val uid = root.listFiles()?.firstOrNull { it.name.matches(Regex("[0-9a-fA-F]+\\.uid")) }
        uid?.let { "ExoPlayerCacheIndex" + it.nameWithoutExtension }
    }
    private val spans by lazy {
        root.walkTopDown().maxDepth(2).filter { it.name.endsWith(".v3.exo") }
            .groupBy { it.name.substringBefore('.') }
    }
    private fun scan(file: File, sql: String, args: Array<String>? = null, read: (Cursor) -> Unit) {
        if(!file.isFile) return
        SQLiteDatabase.openDatabase(file.path,null,SQLiteDatabase.OPEN_READONLY).use { db ->
            db.rawQuery(sql,args).use { rows -> while(rows.moveToNext()) read(rows) }
        }
    }
    fun read(): List<Map<String,Any>> {
        val rows = mutableListOf<Map<String,Any>>()
        val room = context.getDatabasePath("ffvideo_database")
        scan(room,"SELECT source,id,title,imageUrl,episodeIndex,sourceIndex,currentPosition,duration FROM watch_history ORDER BY watchTime") { c ->
            rows.add(mapOf("kind" to "history","source" to c.getString(0),"id" to c.getString(1),
                "title" to c.getString(2),"cover" to c.getString(3),"index" to c.getInt(4),"line" to c.getInt(5),
                "position" to c.getLong(6)/1000,"duration" to c.getLong(7)/1000))
        }
        scan(room,"SELECT source,id,title,imageUrl FROM favorites ORDER BY addTime") { c ->
            rows.add(mapOf("kind" to "favorite","source" to c.getString(0),"id" to c.getString(1),
                "title" to c.getString(2),"cover" to c.getString(3)))
        }
        if(table!=null)scan(database,"SELECT id,uri,data,mime_type FROM ExoPlayerDownloads WHERE state=3") { c ->
            val parts=c.getString(0).split('|')
            if(parts.size<5||parts[0]!="ffvideo")return@scan
            val meta=c.getBlob(2).toString(Charsets.UTF_8).split('\u0000')
            rows.add(mapOf("kind" to "cache","id" to parts[1],"source" to parts.subList(2,parts.size-2).joinToString("|"),
                "line" to (parts[parts.size-2].toIntOrNull()?:0),"index" to (parts.last().toIntOrNull()?:0),
                "title" to meta.getOrNull(1).orEmpty(),"cover" to if(meta.size>=7)meta[2] else "",
                "url" to c.getString(1),"hls" to (c.getString(3).orEmpty().contains("mpegurl",true)||c.getString(1).contains(".m3u8"))))
        }
        return rows
    }

    fun files(key:String):List<File>{
        val index = table ?: throw IOException("旧缓存索引不可用")
        var id=""
        scan(database,"SELECT id FROM $index WHERE key=?", arrayOf(key)){ id=it.getString(0) }
        return spans[id].orEmpty().sortedBy { it.name.split('.')[1].toLong() }
    }
}

// Do not open a SimpleCache with a different Media3 version: it can upgrade or evict old data.
@UnstableApi
internal class CachedSpanSource(private val original:OriginalLibrary):BaseDataSource(false) {
    private var location:Uri?=null
    private var files=emptyList<File>()
    private var current:RandomAccessFile?=null
    private var cursor=0
    private var remaining=0L
    override fun getUri()=location
    override fun open(spec:DataSpec):Long{
        transferInitializing(spec)
        files=original.files(spec.uri.toString())
        var length=0L
        for(file in files){
            if(file.name.split('.')[1].toLong()!=length)throw IOException("旧缓存缺少分片")
            length+=file.length()
        }
        if(files.isEmpty()||spec.position>length) throw IOException("旧缓存文件不存在")
        remaining=if(spec.length==C.LENGTH_UNSET.toLong())length-spec.position else minOf(spec.length,length-spec.position)
        cursor=0
        var offset=spec.position
        while(cursor<files.size && offset>=files[cursor].length())offset-=files[cursor++].length()
        if(cursor<files.size)current=RandomAccessFile(files[cursor++],"r").apply { seek(offset) }
        location=spec.uri
        transferStarted(spec)
        return remaining
    }
    override fun read(buffer:ByteArray,offset:Int,length:Int):Int{
        if(length==0)return 0
        if(remaining<=0)return C.RESULT_END_OF_INPUT
        while(true){
            val n=current?.read(buffer,offset,minOf(remaining,length.toLong()).toInt()) ?: -1
            if(n>0){remaining-=n;bytesTransferred(n);return n}
            current?.close()
            if(cursor>=files.size)throw IOException("旧缓存中断")
            current=RandomAccessFile(files[cursor++],"r")
        }
    }
    override fun close(){
        current?.close()
        current=null
        if(location!=null){location=null;transferEnded()}
    }
}
