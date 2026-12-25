package com.churma.zelda3;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

final class IniEditor {
    static final String MODERN = "modern";
    static final String CLASSIC_WIDESCREEN = "classic_widescreen";
    static final String CLASSIC = "classic";
    static final String CUSTOM = "custom";
    static final String LAYOUT_DEFAULT =
            "DpadUp,DpadDown,DpadLeft,DpadRight,Back,Start,B,A,Y,X,Lb,Rb";
    static final String LAYOUT_XBOX_ACTION =
            "DpadUp,DpadDown,DpadLeft,DpadRight,Back,Start,A,X,B,Y,Lb,Rb";
    static final String LAYOUT_XBOX_LABELS =
            "DpadUp,DpadDown,DpadLeft,DpadRight,Back,Start,A,B,X,Y,Lb,Rb";

    private static final String[] TOGGLES = {
            "ItemSwitchLR", "ShowMaxItemsInYellow", "MoreActiveBombs", "CarryMoreRupees",
            "TurnWhileDashing", "MirrorToDarkworld", "CancelBirdTravel", "CollectItemsWithSword",
            "BreakPotsWithSword", "DisableLowHealthBeep", "SkipIntroOnKeypress", "MiscBugFixes",
            "GameChangingBugFixes", "ItemBar", "WidescreenCamera", "WidescreenHud", "MinimalHud",
            "SeamlessOverworld", "SelectZoom", "WideTitleScreen", "SecretDetector", "DetailedMap",
            "FastTravel", "DarkWorldBird", "Horse", "LockOn", "Jump", "JumpAttack",
            "ControllerVibration", "ModernMenu"
    };

    private IniEditor() {
    }

    static String title(String preset) {
        if (CLASSIC_WIDESCREEN.equals(preset)) return "Classic widescreen";
        if (CLASSIC.equals(preset)) return "Classic (SNES 4:3)";
        if (CUSTOM.equals(preset)) return "Custom";
        return "Modern (all features)";
    }

    static String getValue(File file, String section, String key, String dflt) {
        String current = "";
        try {
            for (String line : readLines(file)) {
                String trimmed = line.trim();
                if (trimmed.startsWith("[") && trimmed.endsWith("]")) {
                    current = trimmed.substring(1, trimmed.length() - 1).trim();
                } else if (current.equals(section) && !trimmed.isEmpty()
                        && !trimmed.startsWith("#") && trimmed.contains("=")) {
                    int eq = line.indexOf('=');
                    if (line.substring(0, eq).trim().equals(key))
                        return line.substring(eq + 1).trim();
                }
            }
        } catch (IOException ignored) {
        }
        return dflt;
    }

    static void setGamepadControls(File file, String value) throws IOException {
        setValue(file, "GamepadMap", "Controls", value);
        if (LAYOUT_XBOX_ACTION.equals(value))
            setValue(file, "General", "ContextualBack", "1");
        else if (LAYOUT_DEFAULT.equals(value) || LAYOUT_XBOX_LABELS.equals(value))
            setValue(file, "General", "ContextualBack", "0");
    }

    static void setValue(File file, String section, String key, String value) throws IOException {
        List<String> lines = readLines(file);
        List<String> out = new ArrayList<>();
        boolean inSection = false, replaced = false, sectionSeen = false;
        for (String line : lines) {
            String trimmed = line.trim();
            if (trimmed.startsWith("[") && trimmed.endsWith("]")) {
                if (inSection && !replaced) {
                    out.add(key + " = " + value);
                    replaced = true;
                }
                inSection = trimmed.substring(1, trimmed.length() - 1).trim().equals(section);
                if (inSection) sectionSeen = true;
                out.add(line);
                continue;
            }
            if (inSection && !trimmed.isEmpty() && !trimmed.startsWith("#") && trimmed.contains("=")) {
                int eq = line.indexOf('=');
                if (line.substring(0, eq).trim().equals(key)) {
                    out.add(key + " = " + value);
                    replaced = true;
                    continue;
                }
            }
            out.add(line);
        }
        if (inSection && !replaced) {
            out.add(key + " = " + value);
            replaced = true;
        }
        if (!sectionSeen) {
            out.add("");
            out.add("[" + section + "]");
            out.add(key + " = " + value);
        }
        writeLines(file, out);
    }

    static void applyPreset(File file, String preset) throws IOException {
        Map<String, Map<String, String>> values = values(preset);
        List<String> lines = readLines(file);
        List<String> out = new ArrayList<>();
        Set<String> seen = new HashSet<>();
        String section = "";

        for (String line : lines) {
            String trimmed = line.trim();
            if (trimmed.startsWith("[") && trimmed.endsWith("]")) {
                section = trimmed.substring(1, trimmed.length() - 1).trim();
            } else if (!trimmed.isEmpty() && !trimmed.startsWith("#") && trimmed.contains("=")) {
                int eq = line.indexOf('=');
                String key = line.substring(0, eq).trim();
                Map<String, String> wanted = values.get(section);
                if (wanted != null && wanted.containsKey(key)) {
                    out.add(key + " = " + wanted.get(key));
                    seen.add(section + "." + key);
                    continue;
                }
            }
            out.add(line);
        }

        for (Map.Entry<String, Map<String, String>> entry : values.entrySet()) {
            List<String> missing = new ArrayList<>();
            for (Map.Entry<String, String> kv : entry.getValue().entrySet()) {
                if (!seen.contains(entry.getKey() + "." + kv.getKey()))
                    missing.add(kv.getKey() + " = " + kv.getValue());
            }
            if (!missing.isEmpty()) {
                out.add("");
                out.add("[" + entry.getKey() + "]");
                out.addAll(missing);
            }
        }

        writeLines(file, out);
    }

    private static Map<String, Map<String, String>> values(String preset) {
        Map<String, Map<String, String>> values = new LinkedHashMap<>();
        Map<String, String> general = section(values, "General");
        Map<String, String> graphics = section(values, "Graphics");
        Map<String, String> features = section(values, "Features");

        boolean classic = CLASSIC.equals(preset);
        general.put("ExtendedAspectRatio", classic ? "4:3" : "16:9");
        general.put("Autosave", classic ? "0" : "1");

        graphics.put("Fullscreen", "1");
        graphics.put("OutputMethod", "SDL");
        graphics.put("NewRenderer", "1");
        graphics.put("EnhancedMode7", classic ? "0" : "1");
        graphics.put("NoSpriteLimits", classic ? "0" : "1");

        boolean widescreenOnly = CLASSIC_WIDESCREEN.equals(preset);
        for (String key : TOGGLES) {
            boolean on = !classic && (!widescreenOnly
                    || key.equals("WidescreenCamera")
                    || key.equals("WideTitleScreen")
                    || key.equals("DetailedMap"));
            features.put(key, on ? "1" : "0");
        }
        features.put("ZoomOut", classic || widescreenOnly ? "100" : "150");
        return values;
    }

    private static Map<String, String> section(Map<String, Map<String, String>> values, String name) {
        Map<String, String> section = values.get(name);
        if (section == null) {
            section = new LinkedHashMap<>();
            values.put(name, section);
        }
        return section;
    }

    private static List<String> readLines(File file) throws IOException {
        List<String> lines = new ArrayList<>();
        try (BufferedReader reader = new BufferedReader(
                new InputStreamReader(new FileInputStream(file), StandardCharsets.UTF_8))) {
            String line;
            while ((line = reader.readLine()) != null)
                lines.add(line);
        }
        return lines;
    }

    private static void writeLines(File file, List<String> lines) throws IOException {
        try (OutputStreamWriter writer = new OutputStreamWriter(
                new FileOutputStream(file), StandardCharsets.UTF_8)) {
            for (String line : lines) {
                writer.write(line);
                writer.write('\n');
            }
        }
    }
}
