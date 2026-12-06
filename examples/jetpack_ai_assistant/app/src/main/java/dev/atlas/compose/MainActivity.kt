package dev.atlas.compose

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.DrawerValue
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.ModalDrawerSheet
import androidx.compose.material3.ModalNavigationDrawer
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.rememberDrawerState
import androidx.compose.runtime.*
import kotlinx.coroutines.launch
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

data class ChatMsg(val isUser: Boolean, val tag: String, val body: String, val tokens: Int)

data class AtlasPalette(
    val bg: Color,
    val surface: Color,
    val surfaceAlt: Color,
    val border: Color,
    val text: Color,
    val textMuted: Color,
    val accent: Color,
    val accentText: Color,
)

private val LightPalette = AtlasPalette(
    bg = Color(0xFFF7F6F3),
    surface = Color(0xFFFFFFFF),
    surfaceAlt = Color(0xFFF9F9F8),
    border = Color(0xFFEAEAEA),
    text = Color(0xFF111111),
    textMuted = Color(0xFF6B6B68),
    accent = Color(0xFF111111),
    accentText = Color(0xFFFFFFFF),
)

private val DarkPalette = AtlasPalette(
    bg = Color(0xFF141413),
    surface = Color(0xFF1E1E1C),
    surfaceAlt = Color(0xFF252522),
    border = Color(0xFF2E2E2B),
    text = Color(0xFFF5F5F2),
    textMuted = Color(0xFF9A9A94),
    accent = Color(0xFFF5F5F2),
    accentText = Color(0xFF111111),
)

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent { AtlasAiComposeApp() }
    }
}

@Composable
fun AtlasAiComposeApp() {
    var darkMode by remember { mutableStateOf(false) }
    var sidebarOpen by remember { mutableStateOf(true) }
    var activeTab by remember { mutableIntStateOf(0) } // 0: Chat, 1: Tools, 2: Memory, 3: Config
    var activeThread by remember { mutableIntStateOf(0) }
    var promptPreset by remember { mutableIntStateOf(0) }
    var profileIdx by remember { mutableIntStateOf(0) }

    var webSearch by remember { mutableStateOf(true) }
    var codeExec by remember { mutableStateOf(true) }
    var fileRead by remember { mutableStateOf(true) }
    var memSync by remember { mutableStateOf(false) }
    var temperature by remember { mutableFloatStateOf(0.35f) }
    var maxTokens by remember { mutableFloatStateOf(0.60f) }

    val messages = remember {
        mutableStateListOf(
            ChatMsg(false, "ATLAS", "Ready. Loaded workspace context and 4 active tools.", 42),
            ChatMsg(true, "YOU", "Audit the GLES3 batching pipeline for draw-call spikes.", 18),
            ChatMsg(false, "TOOL", "Inspected DrawList: 64B aligned instances, shader clip rect active. Total draw calls: 1.", 64),
        )
    }

    val memories = remember {
        mutableStateListOf<String>().apply {
            for (i in 1..20) add("Memory #$i: Cached context vector & token index")
        }
    }

    val pal = if (darkMode) DarkPalette else LightPalette
    val totalTokens = messages.sumOf { it.tokens }
    val enabledTools = listOf(webSearch, codeExec, fileRead, memSync).count { it }
    val presets = listOf("Audit UI", "Optimize", "Explain")
    val drawerState = rememberDrawerState(DrawerValue.Closed)
    val scope = rememberCoroutineScope()

    ModalNavigationDrawer(
        drawerState = drawerState,
        drawerContent = {
            ModalDrawerSheet(
                modifier = Modifier.width(230.dp),
                drawerContainerColor = pal.surface,
                drawerContentColor = pal.text
            ) {
                Column(
                    modifier = Modifier
                        .fillMaxSize()
                        .statusBarsPadding()
                        .padding(14.dp),
                    verticalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text("Atlas Drawer", color = pal.text, fontSize = 16.sp, fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace)
                        SmallButton("Close", pal.surfaceAlt, pal.text, pal.border) {
                            scope.launch { drawerState.close() }
                        }
                    }
                    Box(Modifier.fillMaxWidth().height(1.dp).background(pal.border))
                    Text("SECTIONS", color = pal.textMuted, fontSize = 10.sp, fontFamily = FontFamily.Monospace)
                    listOf("Chat", "Tools", "Memory", "Config").forEachIndexed { idx, label ->
                        NavItem(label, activeTab == idx, pal) {
                            activeTab = idx
                            scope.launch { drawerState.close() }
                        }
                    }
                    Box(Modifier.fillMaxWidth().height(1.dp).background(pal.border))
                    Text("THREADS", color = pal.textMuted, fontSize = 10.sp, fontFamily = FontFamily.Monospace)
                    listOf("Main", "Kernel", "Shader").forEachIndexed { idx, label ->
                        NavItem(label, activeThread == idx, pal) {
                            activeThread = idx
                            scope.launch { drawerState.close() }
                        }
                    }
                    Spacer(Modifier.weight(1f))
                    ToggleRow("Dark Mode", darkMode, pal) { darkMode = it }
                }
            }
        }
    ) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(pal.bg)
            .statusBarsPadding()
            .padding(10.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        // Top Bar
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(10.dp))
                .background(pal.surface)
                .border(1.dp, pal.border, RoundedCornerShape(10.dp))
                .padding(horizontal = 10.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                SmallButton(
                    text = "Drawer",
                    bg = pal.accent,
                    fg = pal.accentText,
                    border = pal.accent,
                    onClick = { scope.launch { drawerState.open() } }
                )
                SmallButton(
                    text = if (sidebarOpen) "Hide" else "Side",
                    bg = pal.surfaceAlt,
                    fg = pal.text,
                    border = pal.border,
                    onClick = { sidebarOpen = !sidebarOpen }
                )
                Column {
                    Text("Atlas AI", color = pal.text, fontSize = 16.sp, fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace)
                    Text("Compose | $totalTokens tok", color = pal.textMuted, fontSize = 11.sp, fontFamily = FontFamily.Monospace)
                }
            }
            PastelTag("READY", Color(0xFFEDF3EC), Color(0xFF346538))
        }

        // Main Split: Sidebar + Content
        Row(
            modifier = Modifier.fillMaxSize(),
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            if (sidebarOpen) {
                Column(
                    modifier = Modifier
                        .width(96.dp)
                        .fillMaxHeight()
                        .clip(RoundedCornerShape(10.dp))
                        .background(pal.surface)
                        .border(1.dp, pal.border, RoundedCornerShape(10.dp))
                        .padding(8.dp),
                    verticalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    Text("NAV", color = pal.textMuted, fontSize = 10.sp, fontFamily = FontFamily.Monospace)
                    val tabs = listOf("Chat", "Tools", "Memory", "Config")
                    tabs.forEachIndexed { idx, label ->
                        NavItem(label, activeTab == idx, pal) { activeTab = idx }
                    }
                    Spacer(Modifier.height(4.dp))
                    Box(Modifier.fillMaxWidth().height(1.dp).background(pal.border))
                    Text("THREADS", color = pal.textMuted, fontSize = 10.sp, fontFamily = FontFamily.Monospace)
                    val threads = listOf("Main", "Kernel", "Shader")
                    threads.forEachIndexed { idx, label ->
                        NavItem(label, activeThread == idx, pal) { activeThread = idx }
                    }
                    Spacer(Modifier.weight(1f))
                    PastelTag("COMPOSE", Color(0xFFE1F3FE), Color(0xFF1F6C9F))
                }
            }

            // Content Pane
            Column(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxHeight(),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                when (activeTab) {
                    0 -> {
                        // Quick prompt chips
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(6.dp)
                        ) {
                            presets.forEachIndexed { idx, p ->
                                SmallButton(
                                    text = p,
                                    bg = if (promptPreset == idx) pal.accent else pal.surface,
                                    fg = if (promptPreset == idx) pal.accentText else pal.text,
                                    border = pal.border,
                                    onClick = { promptPreset = idx }
                                )
                            }
                        }

                        // Chat Feed
                        LazyColumn(
                            modifier = Modifier
                                .weight(1f)
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(10.dp))
                                .background(pal.surface)
                                .border(1.dp, pal.border, RoundedCornerShape(10.dp))
                                .padding(10.dp),
                            verticalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            itemsIndexed(messages) { _, msg ->
                                Column(
                                    modifier = Modifier
                                        .fillMaxWidth()
                                        .clip(RoundedCornerShape(8.dp))
                                        .background(if (msg.isUser) pal.accent else pal.surfaceAlt)
                                        .border(1.dp, pal.border, RoundedCornerShape(8.dp))
                                        .padding(10.dp),
                                    verticalArrangement = Arrangement.spacedBy(4.dp)
                                ) {
                                    Row(
                                        modifier = Modifier.fillMaxWidth(),
                                        horizontalArrangement = Arrangement.SpaceBetween,
                                        verticalAlignment = Alignment.CenterVertically
                                    ) {
                                        Text(
                                            msg.tag,
                                            color = if (msg.isUser) pal.accentText else pal.textMuted,
                                            fontSize = 10.sp,
                                            fontWeight = FontWeight.Bold,
                                            fontFamily = FontFamily.Monospace
                                        )
                                        Text(
                                            "${msg.tokens}t",
                                            color = if (msg.isUser) pal.accentText else pal.textMuted,
                                            fontSize = 10.sp,
                                            fontFamily = FontFamily.Monospace
                                        )
                                    }
                                    Text(
                                        msg.body,
                                        color = if (msg.isUser) pal.accentText else pal.text,
                                        fontSize = 12.sp,
                                        fontFamily = FontFamily.Monospace
                                    )
                                }
                            }
                        }

                        // Composer Bar
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(10.dp))
                                .background(pal.surface)
                                .border(1.dp, pal.border, RoundedCornerShape(10.dp))
                                .padding(8.dp),
                            horizontalArrangement = Arrangement.spacedBy(6.dp),
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Text(
                                "Prompt: ${presets[promptPreset]}",
                                color = pal.textMuted,
                                fontSize = 11.sp,
                                fontFamily = FontFamily.Monospace,
                                modifier = Modifier.weight(1f)
                            )
                            SmallButton(
                                text = "Send",
                                bg = pal.accent,
                                fg = pal.accentText,
                                border = pal.accent,
                                onClick = {
                                    val p = presets[promptPreset]
                                    messages.add(ChatMsg(true, "YOU", "Run $p on active module.", 14))
                                    messages.add(ChatMsg(false, "ATLAS", "$p complete: 0 regressions, 1 draw call.", 36))
                                }
                            )
                            SmallButton(
                                text = "Clear",
                                bg = Color(0xFFFDEBEC),
                                fg = Color(0xFF9F2F2D),
                                border = Color(0xFFFDEBEC),
                                onClick = {
                                    messages.clear()
                                    messages.add(ChatMsg(false, "ATLAS", "Context cleared.", 8))
                                }
                            )
                        }
                    }

                    1 -> {
                        CardBox(pal) {
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                horizontalArrangement = Arrangement.SpaceBetween,
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Text("Tools", color = pal.text, fontSize = 15.sp, fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace)
                                PastelTag("$enabledTools ACTIVE", Color(0xFFEDF3EC), Color(0xFF346538))
                            }
                            ToggleRow("Web Search", webSearch, pal) { webSearch = it }
                            ToggleRow("Code Exec", codeExec, pal) { codeExec = it }
                            ToggleRow("File Read", fileRead, pal) { fileRead = it }
                            ToggleRow("Mem Sync", memSync, pal) { memSync = it }
                        }
                        CardBox(pal) {
                            Text("Sampling", color = pal.text, fontSize = 14.sp, fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace)
                            Text("Temp: ${(temperature * 100).toInt()}%", color = pal.textMuted, fontSize = 11.sp, fontFamily = FontFamily.Monospace)
                            Slider(
                                value = temperature,
                                onValueChange = { temperature = it },
                                colors = SliderDefaults.colors(thumbColor = pal.accent, activeTrackColor = pal.accent)
                            )
                            Text("Budget: ${(maxTokens * 8192).toInt()} tok", color = pal.textMuted, fontSize = 11.sp, fontFamily = FontFamily.Monospace)
                            Slider(
                                value = maxTokens,
                                onValueChange = { maxTokens = it },
                                colors = SliderDefaults.colors(thumbColor = pal.accent, activeTrackColor = pal.accent)
                            )
                        }
                    }

                    2 -> {
                        CardBox(pal) {
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                horizontalArrangement = Arrangement.SpaceBetween
                            ) {
                                Text("Context", color = pal.text, fontSize = 15.sp, fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace)
                                PastelTag("$totalTokens / 128K", Color(0xFFFBF3DB), Color(0xFF956400))
                            }
                            LinearProgressIndicator(
                                progress = { (totalTokens / 500f).coerceIn(0.05f, 1f) },
                                modifier = Modifier.fillMaxWidth().height(8.dp).clip(RoundedCornerShape(4.dp)),
                                color = pal.accent,
                                trackColor = pal.border
                            )
                        }
                        LazyColumn(
                            modifier = Modifier
                                .weight(1f)
                                .fillMaxWidth()
                                .clip(RoundedCornerShape(10.dp))
                                .background(pal.surface)
                                .border(1.dp, pal.border, RoundedCornerShape(10.dp))
                                .padding(10.dp),
                            verticalArrangement = Arrangement.spacedBy(6.dp)
                        ) {
                            itemsIndexed(memories) { idx, item ->
                                Row(
                                    modifier = Modifier
                                        .fillMaxWidth()
                                        .clip(RoundedCornerShape(6.dp))
                                        .background(pal.surfaceAlt)
                                        .border(1.dp, pal.border, RoundedCornerShape(6.dp))
                                        .padding(10.dp),
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    Text(item, color = pal.text, fontSize = 11.sp, fontFamily = FontFamily.Monospace, modifier = Modifier.weight(1f))
                                    SmallButton("Del", Color(0xFFFDEBEC), Color(0xFF9F2F2D), Color(0xFFFDEBEC)) {
                                        if (idx < memories.size) memories.removeAt(idx)
                                    }
                                }
                            }
                        }
                    }

                    3 -> {
                        CardBox(pal) {
                            Text("Config", color = pal.text, fontSize = 15.sp, fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace)
                            ToggleRow("Dark Mode", darkMode, pal) { darkMode = it }
                            Text("Profile", color = pal.textMuted, fontSize = 11.sp, fontFamily = FontFamily.Monospace)
                            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                listOf("Concise", "Strict", "Review").forEachIndexed { idx, name ->
                                    SmallButton(
                                        text = name,
                                        bg = if (profileIdx == idx) pal.accent else pal.surfaceAlt,
                                        fg = if (profileIdx == idx) pal.accentText else pal.text,
                                        border = pal.border,
                                        onClick = { profileIdx = idx }
                                    )
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    }
}

@Composable
private fun CardBox(pal: AtlasPalette, content: @Composable ColumnScope.() -> Unit) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(10.dp))
            .background(pal.surface)
            .border(1.dp, pal.border, RoundedCornerShape(10.dp))
            .padding(12.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp),
        content = content
    )
}

@Composable
private fun NavItem(label: String, active: Boolean, pal: AtlasPalette, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(6.dp))
            .background(if (active) pal.accent else pal.surface)
            .clickable(onClick = onClick)
            .padding(horizontal = 8.dp, vertical = 8.dp)
    ) {
        Text(
            label,
            color = if (active) pal.accentText else pal.textMuted,
            fontSize = 11.sp,
            fontWeight = FontWeight.Medium,
            fontFamily = FontFamily.Monospace
        )
    }
}

@Composable
private fun SmallButton(text: String, bg: Color, fg: Color, border: Color, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .clip(RoundedCornerShape(6.dp))
            .background(bg)
            .border(1.dp, border, RoundedCornerShape(6.dp))
            .clickable(onClick = onClick)
            .padding(horizontal = 10.dp, vertical = 6.dp)
    ) {
        Text(text, color = fg, fontSize = 11.sp, fontWeight = FontWeight.Medium, fontFamily = FontFamily.Monospace)
    }
}

@Composable
private fun PastelTag(text: String, bg: Color, fg: Color) {
    Box(
        modifier = Modifier
            .clip(RoundedCornerShape(999.dp))
            .background(bg)
            .padding(horizontal = 8.dp, vertical = 4.dp)
    ) {
        Text(text, color = fg, fontSize = 10.sp, fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace)
    }
}

@Composable
private fun ToggleRow(label: String, checked: Boolean, pal: AtlasPalette, onChange: (Boolean) -> Unit) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.SpaceBetween,
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text(label, color = pal.text, fontSize = 12.sp, fontFamily = FontFamily.Monospace)
        Switch(
            checked = checked,
            onCheckedChange = onChange,
            colors = SwitchDefaults.colors(checkedTrackColor = pal.accent, checkedThumbColor = pal.accentText)
        )
    }
}
