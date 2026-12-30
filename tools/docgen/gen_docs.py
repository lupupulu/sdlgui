#!/usr/bin/env python3
"""把 Doxygen XML 整理成“每个符号一页”的 HTML，并写出 CHM 工程文件。

用法：
    gen_docs.py --xml build/docgen/xml --out docs --notes tools/docgen/notes.toml \
        src/sdlgui.h src/sdlgui_fwd.h src/sdlgui_app.h src/theme.h \
        src/sdlgui_common.h src/layout.h src/widget.h src/input.h \
        src/selection.h src/vwindow.h

输出：
    <out>/html/index.html              总览
    <out>/html/<header>.html           头文件总览（分类默认页）
    <out>/html/<header>/group-*.html   分组页
    <out>/html/<header>/<symbol>.html  每个函数 / 结构体 / 枚举 / typedef / 宏一页
    <out>/html/style.css
    <out>/sdlgui.hhp                   仅 chmcmd 使用
    <out>/toc.hhc                      仅 chmcmd 使用
    <out>/sdlgui.hhk                   仅 chmcmd 使用（关键字索引）

Doxygen 只负责解析源码和注释；页面结构、分组和样式都在这里控制。
"""

import argparse
import html
import re
import shutil
import sys
import tomllib
import xml.etree.ElementTree as ET
from pathlib import Path

# 页面的分组顺序。prefixes 同时用于函数、类型和宏的归组；
# 匹配不到的项归到第一组。
PAGES = [
    {
        "key": "sdlgui",
        "file": "sdlgui.h",
        "groups": [
            ("init", "初始化与配置", ("SDLGUI_", "sdlgui_init", "sdlgui_quit", "sdlgui_theme_", "sdlgui_create_window", "sdlgui_attach_renderer", "sdlgui_set_window_icon", "sdlgui_is_embedded", "sdlgui_set_min_window_size", "sdlgui_prepare_assets", "sdlgui_message")),
            ("window", "窗口", ("sdlgui_window_", "layout_get_window", "sdlgui_set_window", "sdlgui_get_window", "sdlgui_set_renderer", "sdlgui_get_renderer")),
            ("frame", "事件与帧", ("sdlgui_handle_event", "sdlgui_render_", "sdlgui_get_scale", "sdlgui_get_logical_size", "sdlgui_sync_render_geometry", "sdlgui_enable_live_resize", "sdlgui_disable_live_resize")),
            ("mouse", "鼠标与滚轮", ("sdlgui_set_mouse", "sdlgui_get_mouse", "sdlgui_consume_wheel", "sdlgui_window_cursor")),
        ],
    },
    {
        "key": "sdlgui_fwd",
        "file": "sdlgui_fwd.h",
        "groups": [("api", "", ("SDL",))],
    },
    {
        "key": "sdlgui_app",
        "file": "sdlgui_app.h",
        "groups": [("api", "", ("sdlgui_app",))],
    },
    {
        "key": "theme",
        "file": "theme.h",
        "groups": [
            ("config", "主题配置", ("theme_init", "theme_load", "theme_quit", "theme_window_clear", "theme_set", "theme_apply", "theme_get", "theme_select", "theme_color", "theme_text", "font_weight", "TEXT_")),
            ("font", "字体", ("font_desc_t", "theme_obtain_font", "theme_find_font")),
            ("icon", "图标", ("theme_obtain_icon",)),
        ],
    },
    {
        "key": "sdlgui_common",
        "file": "sdlgui_common.h",
        "groups": [
            ("base", "对齐与事件", ("align_", "ALIGN_", "layout_event", "layout_window_mode", "button_", "BUTTON_")),
            ("layout", "布局基础", ("layout_", "LAYOUT_", "SDLGUI_", "SUBLAYOUT_", "TYPE_")),
            ("draft", "绘制草稿", ("draft_", "DRAFT_")),
            ("bbox", "命中判定", ("bbox_", "BBOX_")),
        ],
    },
    {
        "key": "layout",
        "file": "layout.h",
        "groups": [("api", "", ("layout_",))],
    },
    {
        "key": "widget",
        "file": "widget.h",
        "groups": [
            ("button", "按钮与开关", ("widget_button", "widget_switch", "widget_checkbox", "widget_size_func", "WIDGET_MENU_")),
            ("selector", "选择器与标签页", ("widget_selector", "widget_slider_vertical", "widget_set_tab", "widget_sidebar")),
            ("progress", "进度与滑块", ("widget_progress", "widget_slider", "widget_textbox")),
            ("item", "行项与列表", ("widget_item", "widget_message")),
            ("menu", "菜单", ("widget_menu",)),
            ("table", "表格", ("widget_table",)),
            ("controller", "手柄光标", ("widget_controller_point",)),
        ],
    },
    {
        "key": "input",
        "file": "input.h",
        "groups": [("api", "", ("layout_input", "input_", "widget_input", "widget_file_input", "widget_search_input"))],
    },
    {
        "key": "selection",
        "file": "selection.h",
        "groups": [("api", "", ("selection_",))],
    },
    {
        "key": "vwindow",
        "file": "vwindow.h",
        "groups": [("api", "", ("vwindow_",))],
    },
]

DOCTYPE = ('<!DOCTYPE HTML PUBLIC "-//W3C//DTD HTML 4.01 Transitional//EN" '
           '"http://www.w3.org/TR/html4/loose.dtd">')

BLOCK_TAGS = {
    "para", "parameterlist", "simplesect", "itemizedlist", "orderedlist",
    "programlisting", "verbatim", "table", "heading",
}

# 中文注释在源码里按行折行，Doxygen 会把换行变成空格。两个汉字/全角标点
# 之间的空格是折行产生的，渲染时去掉；中英文之间的空格保留。
CJK_RANGES = "\u2e80-\u9fff\u3000-\u303f\uff00-\uffef"


def normalize_text(text):
    text = re.sub(r"\s+", " ", text or "")
    return re.sub(
        r"(?<=[%s])\s+(?=[%s])" % (CJK_RANGES, CJK_RANGES),
        "",
        text,
    )

KIND_LABELS = {
    "struct": "结构体",
    "enum": "枚举",
    "typedef": "类型别名",
    "function": "函数",
    "define": "宏",
}


def e(text):
    """转义为 HTML 文本。"""
    return html.escape(text or "", quote=False)


def one_line(text):
    return re.sub(r"\s+", " ", text or "").strip()


def element_text(el):
    if el is None:
        return ""
    return one_line("".join(el.itertext()))


def has_text(el):
    return el is not None and element_text(el) != ""


# ---------------------------------------------------------------------------
# Doxygen 描述（XML 片段）渲染
# ---------------------------------------------------------------------------

def render_mixed(el):
    parts = []

    if el.text:
        parts.append(e(normalize_text(el.text)))

    for child in el:
        if child.tag in BLOCK_TAGS:
            parts.append(render_block(child))
        else:
            parts.append(render_inline(child))
        if child.tail:
            parts.append(e(normalize_text(child.tail)))

    return "".join(parts)


def render_inline(el):
    tag = el.tag
    if tag == "bold":
        return "<strong>%s</strong>" % render_mixed(el)
    if tag == "emphasis":
        return "<em>%s</em>" % render_mixed(el)
    if tag == "computeroutput":
        return "<code>%s</code>" % render_mixed(el)
    if tag == "ref":
        return "<code>%s</code>" % e(element_text(el))
    if tag == "ulink":
        return '<a href="%s">%s</a>' % (e(el.get("url", "")), render_mixed(el))
    if tag == "linebreak":
        return "<br>"
    if tag == "sp":
        return " "
    if tag == "anchor":
        return ""
    return render_mixed(el)


def strip_para(text):
    text = text.strip()
    m = re.fullmatch(r"<p>(.*)</p>", text, flags=re.S)
    if m:
        return m.group(1).strip()
    return text


def render_parameterlist(el):
    kind = el.get("kind", "param")
    title = {
        "param": "参数",
        "templateparam": "模板参数",
        "retval": "返回值",
    }.get(kind, "参数")

    rows = []
    for item in el.findall("parameteritem"):
        names = []
        for pname in item.iter("parametername"):
            direction = pname.get("direction", "")
            label = "<code>%s</code>" % e(element_text(pname))
            if direction:
                label += ' <span class="dir">%s</span>' % e(direction)
            names.append(label)

        desc_el = item.find("parameterdescription")
        desc = strip_para(render_mixed(desc_el)) if desc_el is not None else ""
        rows.append(
            '<tr><td class="pname">%s</td><td>%s</td></tr>'
            % ("<br>".join(names), desc)
        )

    return (
        '<table class="params"><tr><th>%s</th><th>说明</th></tr>%s</table>'
        % (e(title), "".join(rows))
    )


def render_simplesect(el):
    kind = el.get("kind", "note")
    labels = {
        "return": "返回",
        "note": "注意",
        "warning": "警告",
        "see": "参见",
        "since": "自",
        "pre": "前置条件",
        "post": "后置条件",
    }
    cls = "ret" if kind == "return" else "note"
    inner = strip_para(render_mixed(el)).strip()
    return '<div class="%s"><span class="label">%s</span>%s</div>' % (
        cls, e(labels.get(kind, kind)), inner)


def render_block(el):
    tag = el.tag

    if tag == "para":
        inner = render_mixed(el).strip()
        for child in el:
            if child.tag in BLOCK_TAGS:
                return '<div class="para">%s</div>' % inner
        return "<p>%s</p>" % inner

    if tag == "parameterlist":
        return render_parameterlist(el)

    if tag == "simplesect":
        return render_simplesect(el)

    if tag in ("itemizedlist", "orderedlist"):
        list_tag = "ul" if tag == "itemizedlist" else "ol"
        items = "".join(
            "<li>%s</li>" % strip_para(render_mixed(li))
            for li in el.findall("listitem")
        )
        return "<%s>%s</%s>" % (list_tag, items, list_tag)

    if tag in ("programlisting", "verbatim"):
        return '<pre class="code">%s</pre>' % e(
            "".join(el.itertext()).strip("\n"))

    if tag in ("briefdescription", "detaileddescription", "parameterdescription"):
        return render_mixed(el)

    return render_inline(el)


def render_description(el):
    if el is None:
        return ""
    return render_mixed(el).strip()


# ---------------------------------------------------------------------------
# 源码辅助：字段注释、内嵌匿名结构体
# ---------------------------------------------------------------------------

def clean_comment(block):
    block = block.strip()
    block = re.sub(r"^/\*+", "", block)
    block = re.sub(r"\*/$", "", block)
    lines = []
    for line in block.splitlines():
        line = line.strip()
        line = re.sub(r"^\*+\s?", "", line)
        if line:
            lines.append(line)
    return one_line(" ".join(lines))


def preceding_line_comment(lines, lineno):
    """取声明前紧挨着的若干行 `//` 注释。"""
    index = lineno - 2
    blank = 0
    while index >= 0 and not lines[index].strip():
        index -= 1
        blank += 1
        if blank > 2:
            return ""
    collected = []
    while index >= 0:
        stripped = lines[index].strip()
        if stripped.startswith("//"):
            collected.insert(0, stripped[2:].strip())
            index -= 1
            continue
        break
    return one_line(" ".join(collected))


def preceding_comment(lines, lineno):
    """取声明前紧挨着的普通 /* ... */ 或 // 注释；Doxygen 注释交给 XML。"""
    index = lineno - 2
    blank = 0
    while index >= 0 and not lines[index].strip():
        index -= 1
        blank += 1
        if blank > 2:
            return ""
    if index < 0:
        return ""
    if lines[index].strip().startswith("//"):
        return preceding_line_comment(lines, lineno)
    if not lines[index].rstrip().endswith("*/"):
        return ""

    start = index
    while start >= 0 and "/*" not in lines[start]:
        start -= 1
    if start < 0:
        return ""

    # 说明必须是独立的一行注释；`int x; /* ... */` 属于字段自己的行尾注释，
    # 不能当成后面字段的说明。
    if lines[start][:lines[start].index("/*")].strip():
        return ""

    block = "\n".join(lines[start:index + 1])
    if block.lstrip().startswith("/**"):
        return ""
    return clean_comment(block)


def trailing_comment(raw):
    """取行尾的 // 或 /* ... */ 注释，忽略字符串字面量里的 //。"""
    quote = None
    index = 0
    while index < len(raw):
        ch = raw[index]
        if quote:
            if ch == "\\":
                index += 2
                continue
            if ch == quote:
                quote = None
        elif ch in ("'", '"'):
            quote = ch
        elif ch == "/" and index + 1 < len(raw):
            if raw[index + 1] == "/":
                return raw[index + 2:].strip()
            if raw[index + 1] == "*":
                end = raw.find("*/", index + 2)
                if end >= 0:
                    return clean_comment(raw[index:end + 2])
        index += 1
    return ""


def field_comment(lines, lineno):
    raw = lines[lineno - 1] if 0 <= lineno - 1 < len(lines) else ""
    comment = trailing_comment(raw)
    if comment:
        return comment
    return preceding_comment(lines, lineno)


def nested_struct_type(line):
    """把 struct{char *arr;size_t size,real;} 变成可读的 struct { ... }。"""
    match = re.search(r"struct\s*\{", line)
    if not match:
        return ""
    start = line.index("{", match.start())
    depth = 0
    for i in range(start, len(line)):
        ch = line[i]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                body = line[start + 1:i]
                body = re.sub(r"\s+", " ", body).strip()
                body = re.sub(r";\s*", "; ", body)
                body = re.sub(r",\s*", ", ", body)
                body = body.rstrip("; ").strip()
                return "struct { %s }" % body
    return ""


def anonymous_type(source_lines, lineno):
    """从字段行向上找出所属的匿名 struct/union/enum 并整理成一行。"""
    for start in range(lineno - 1, max(-1, lineno - 31), -1):
        match = re.search(r"\b(struct|union|enum)\s*\{", source_lines[start])
        if not match:
            continue
        kind = match.group(1)
        depth = 0
        parts = []
        for index in range(start, len(source_lines)):
            text = source_lines[index]
            if index == start:
                text = text[match.end():]
                depth = 1
            brace = None
            for pos, ch in enumerate(text):
                if ch == "{":
                    depth += 1
                elif ch == "}":
                    depth -= 1
                    if depth == 0:
                        brace = pos
                        break
            if brace is not None:
                parts.append(text[:brace])
                body = " ".join(parts)
                body = re.sub(r"\s+", " ", body).strip()
                body = re.sub(r";\s*", "; ", body)
                body = re.sub(r",\s*", ", ", body)
                body = body.rstrip("; ").strip()
                return "%s { %s }" % (kind, body)
            parts.append(text)
    return ""


# ---------------------------------------------------------------------------
# C 声明格式化
# ---------------------------------------------------------------------------

def param_text(param):
    typ = element_text(param.find("type"))
    name = element_text(param.find("declname"))
    if name:
        if typ.endswith("*"):
            text = typ + name
        elif typ:
            text = typ + " " + name
        else:
            text = name
    else:
        text = typ

    default = param.find("defval")
    if default is not None:
        text += " = " + element_text(default)
    return text


def function_signature(member):
    ret = element_text(member.find("type"))
    name = element_text(member.find("name"))
    params = [param_text(p) for p in member.findall("param")]

    if ret:
        head = ret + ("" if ret.endswith("*") else " ") + name
    else:
        head = name

    one = "%s(%s);" % (head, ", ".join(params))
    if len(one) <= 92:
        return one

    lines = [head + "("]
    for index, param in enumerate(params):
        suffix = "," if index + 1 < len(params) else ""
        lines.append("    " + param + suffix)
    lines.append(");")
    return "\n".join(lines)


def typedef_declaration(member):
    name = element_text(member.find("name"))
    typ = element_text(member.find("type"))
    args = element_text(member.find("argsstring"))

    # Doxygen 对函数指针 typedef 的 definition 是 `typedef void(*) name(...)`，
    # 不是合法 C；用 type/argsstring 重新拼。
    if "(*)" in typ:
        base = typ.replace("(*)", "").strip()
        return "typedef %s (*%s)%s;" % (base, name, args)

    definition = element_text(member.find("definition"))
    if not definition:
        definition = "typedef %s %s" % (typ, name)
    definition = re.sub(r"\(\*\s*", "(*", definition)
    return definition + ";"


def macro_declaration(member):
    name = element_text(member.find("name"))
    params = [
        element_text(p.find("defname"))
        for p in member.findall("param")
    ]
    head = "#define " + name
    if params:
        head += "(" + ", ".join(params) + ")"

    init_el = member.find("initializer")
    raw = "".join(init_el.itertext()) if init_el is not None else ""
    raw = raw.replace("\r\n", "\n")

    if "\\\n" in raw or raw.rstrip().endswith("\\"):
        body = []
        for line in raw.split("\n"):
            line = line.rstrip()
            if line.endswith("\\"):
                line = line[:-1].rstrip()
            body.append(line)
        while body and not body[-1].strip():
            body.pop()
        rendered = []
        for index, line in enumerate(body):
            suffix = " \\" if index + 1 < len(body) else ""
            rendered.append("    " + line + suffix)
        return head + " \\\n" + "\n".join(rendered)

    init = one_line(raw)
    return head + (" " + init if init else "")


# ---------------------------------------------------------------------------
# 数据收集
# ---------------------------------------------------------------------------

def load_compound(xml_dir, refid):
    root = ET.parse(xml_dir / (refid + ".xml")).getroot()
    return root.find("compounddef")


def collect_struct_fields(compound, source_lines):
    fields = []
    for section in compound.findall("sectiondef"):
        if section.get("kind") != "public-attrib":
            continue
        for member in section.findall("memberdef"):
            if member.get("kind") != "variable":
                continue

            name = element_text(member.find("name"))
            typ = element_text(member.find("type"))
            location = member.find("location")
            line = int(location.get("line")) if location is not None else 0

            if "::@" in typ:
                typ = anonymous_type(source_lines, line) or "struct"

            fields.append({
                "name": name,
                "type": typ,
                "bitfield": member.findtext("bitfield"),
                "desc": field_comment(source_lines, line) if line else "",
                "line": line,
            })

    fields.sort(key=lambda field: field["line"])
    return fields


def assign_group(name, groups):
    for gid, _title, prefixes in groups:
        for prefix in prefixes:
            if name == prefix or name.startswith(prefix):
                return gid
    return groups[0][0]


def member_line(member):
    location = member.find("location")
    if location is None:
        return 0
    return int(location.get("declline") or location.get("line") or 0)


def implementation_start(source_lines):
    for index, line in enumerate(source_lines, 1):
        if re.match(r"\s*#ifdef\s+\w+_IMPLEMENTATION\b", line):
            return index
    return 1 << 60



def source_defines(source_lines, impl_line, header_name):
    """Doxygen 不预处理时不提取 #define，直接从公开段扫描。"""
    stem = header_name.rsplit(".", 1)[0].upper()
    guards = {
        header_name.upper().replace(".", "_"),
        stem + "_H",
        "SDLGUI_" + stem + "_H",
    }
    # 临时辅助宏在头文件后半段会被 #undef，不进入文档。
    undefined = set()
    for line in source_lines[:impl_line - 1]:
        match = re.match(r"\s*#\s*undef\s+([A-Za-z_]\w*)", line)
        if match is not None:
            undefined.add(match.group(1))
    defines = []
    seen = set()
    index = 0
    while index < impl_line - 1 and index < len(source_lines):
        line = source_lines[index]
        match = re.match(
            r"\s*#\s*define\s+([A-Za-z_]\w*)(\([^)]*\))?(.*)$", line)
        if match is None:
            index += 1
            continue
        name = match.group(1)
        if name in guards or name in undefined:
            index += 1
            continue
        start = index
        block = [line.rstrip()]
        while block[-1].endswith("\\") and index + 1 < impl_line - 1:
            index += 1
            block.append(source_lines[index].rstrip())
        if len(block) == 1:
            decl = block[0].strip()
        else:
            decl = "\n".join([block[0].strip()] + block[1:])
        if name in seen:
            for entry in defines:
                if entry["name"] == name and decl not in entry["decl"]:
                    entry["decl"] += "\n" + decl
            index += 1
            continue
        defines.append({
            "kind": "define",
            "name": name,
            "line": start + 1,
            "decl": decl,
        })
        seen.add(name)
        index += 1
    return defines

def collect_page(xml_dir, file_refid, page, notes, header_path):
    source_lines = header_path.read_text(encoding="utf-8").splitlines()
    impl_line = implementation_start(source_lines)
    file_cd = load_compound(xml_dir, file_refid)

    struct_names = set()
    structs = []
    for refid in [el.get("refid") for el in file_cd.findall("innerclass")]:
        compound = load_compound(xml_dir, refid)
        name = element_text(compound.find("compoundname"))
        if not name or "::" in name or name in struct_names:
            continue
        location = compound.find("location")
        line = int(location.get("line")) if location is not None else 0
        if line and line >= impl_line:
            continue
        struct_names.add(name)
        structs.append({
            "kind": "struct",
            "name": name,
            "line": line,
            "compound": compound,
            "fields": collect_struct_fields(compound, source_lines),
        })

    enums = []
    typedefs = []
    functions = []
    seen = {"enum": set(), "typedef": set(), "function": set()}

    for section in file_cd.findall("sectiondef"):
        for member in section.findall("memberdef"):
            member_kind = member.get("kind")
            name = element_text(member.find("name"))
            line = member_line(member)
            if line and line >= impl_line:
                continue
            if member_kind in seen:
                if name in seen[member_kind]:
                    continue
                seen[member_kind].add(name)

            if member_kind == "enum":
                if name.startswith("@"):
                    # 类型 ID 和结构内匿名枚举没有稳定名字，不单独成页。
                    continue
                values = []
                for value in member.findall("enumvalue"):
                    values.append({
                        "name": element_text(value.find("name")),
                        "init": element_text(value.find("initializer")),
                    })
                enums.append({
                    "kind": "enum",
                    "name": name,
                    "line": line,
                    "values": values,
                })

            elif member_kind == "typedef":
                if name in ("size_t", "ssize_t") or name in struct_names:
                    continue
                definition = element_text(member.find("definition"))
                if page["key"] != "sdlgui_fwd" and \
                        definition == "typedef struct %s %s" % (name, name):
                    # 仅前置声明，定义在对应头文件里单独生成页面。
                    continue
                typedefs.append({
                    "kind": "typedef",
                    "name": name,
                    "line": line,
                    "decl": typedef_declaration(member),
                })

            elif member_kind == "function":
                if name == "__attribute__" or name.isupper():
                    continue
                functions.append({
                    "kind": "function",
                    "name": name,
                    "line": line,
                    "member": member,
                    "signature": function_signature(member),
                })

    function_names = {item["name"] for item in functions}
    defines = [
        item for item in source_defines(source_lines, impl_line, page["file"])
        if item["name"] not in function_names
    ]

    types = structs + enums + typedefs
    types.sort(key=lambda item: item["line"])
    functions.sort(key=lambda item: item["line"])
    defines.sort(key=lambda item: item["line"])

    groups = page["groups"]
    grouped_types = {gid: [] for gid, _title, _prefixes in groups}
    grouped_functions = {gid: [] for gid, _title, _prefixes in groups}
    grouped_defines = {gid: [] for gid, _title, _prefixes in groups}

    for item in types:
        grouped_types[assign_group(item["name"], groups)].append(item)
    for item in functions:
        grouped_functions[assign_group(item["name"], groups)].append(item)
    for item in defines:
        grouped_defines[assign_group(item["name"], groups)].append(item)

    return {
        "types": types,
        "functions": functions,
        "defines": defines,
        "grouped_types": grouped_types,
        "grouped_functions": grouped_functions,
        "grouped_defines": grouped_defines,
    }


# ---------------------------------------------------------------------------
# 页面渲染
# ---------------------------------------------------------------------------

STYLE_CSS = """\
body {
    margin: 0;
    padding: 0;
    background: #f2f5f8;
    color: #1f2933;
    font-family: "Segoe UI", "Microsoft YaHei", "PingFang SC", Arial, sans-serif;
    font-size: 15px;
    line-height: 1.7;
}
a { color: #0b63a8; text-decoration: none; }
a:hover { text-decoration: underline; }

.topbar {
    background: #1f2933;
    color: #cbd2d9;
    padding: 10px 0;
}
.topbar-inner {
    max-width: 1040px;
    margin: 0 auto;
    padding: 0 24px;
}
.brand {
    color: #ffffff;
    font-size: 18px;
    font-weight: 600;
    margin-right: 18px;
}
.toplinks a {
    color: #cbd2d9;
    margin-right: 14px;
}
.toplinks a.current { color: #ffffff; font-weight: 600; }

.wrap {
    max-width: 1040px;
    margin: 0 auto;
    padding: 24px;
}

.pagehead, .card, .fn, .toc, .intro {
    background: #ffffff;
    border: 1px solid #d9e2ec;
}
.pagehead {
    padding: 22px 28px;
    margin-bottom: 18px;
}
h1 {
    margin: 0 0 2px 0;
    font-size: 28px;
    color: #102a43;
    font-family: Consolas, "Courier New", monospace;
}
.subtitle {
    margin: 0 0 12px 0;
    color: #52606d;
    font-size: 16px;
}
.lead { margin: 0 0 10px 0; }
.tips {
    margin: 10px 0 0 0;
    padding-left: 20px;
    color: #3e4c59;
}
.tips li { margin: 3px 0; }

.toc {
    padding: 10px 18px;
    margin-bottom: 18px;
    color: #52606d;
}
.toc strong { color: #102a43; margin-right: 10px; }
.toc a { margin-right: 16px; }
.count {
    display: inline-block;
    margin-left: 6px;
    padding: 0 7px;
    background: #e4eaf1;
    color: #486581;
    font-size: 12px;
    font-weight: normal;
    line-height: 20px;
}
h2 {
    margin: 30px 0 12px 0;
    padding-bottom: 6px;
    border-bottom: 2px solid #0b63a8;
    color: #102a43;
    font-size: 22px;
}
h3 {
    margin: 22px 0 10px 0;
    color: #243b53;
    font-size: 17px;
}

.card, .fn { margin-bottom: 14px; }
.card-head, .fn-head {
    padding: 10px 14px;
    background: #eef2f7;
    border-bottom: 1px solid #d9e2ec;
}
.name {
    color: #0b4f8a;
    font-family: Consolas, "Courier New", monospace;
    font-size: 15px;
    font-weight: 600;
}
.kind {
    margin-left: 10px;
    color: #627d98;
    font-size: 12px;
}
.brief { padding: 10px 14px 0 14px; }
.brief p:first-child { margin-top: 0; }
.brief p:last-child { margin-bottom: 0; }
.detail { padding: 0 14px 10px 14px; }
.detail p { margin: 8px 0; }

pre.sig, pre.decl {
    margin: 10px 14px;
    padding: 10px 14px;
    background: #f5f7fa;
    border-left: 4px solid #0b63a8;
    color: #243b53;
    font-family: Consolas, "Courier New", monospace;
    font-size: 13px;
    line-height: 1.55;
    white-space: pre-wrap;
    word-wrap: break-word;
    overflow: auto;
}
pre.code {
    padding: 10px 14px;
    background: #f5f7fa;
    border: 1px solid #d9e2ec;
    font-family: Consolas, "Courier New", monospace;
    font-size: 13px;
    overflow: auto;
}

table { border-collapse: collapse; width: 100%; }
.fields { margin: 10px 0 0 0; }
.fields th, .fields td {
    border-top: 1px solid #e4e9f0;
    padding: 6px 14px;
    text-align: left;
    vertical-align: top;
}
.fields th {
    background: #f8fafc;
    color: #52606d;
    font-weight: 600;
    font-size: 13px;
}
.fields .fname { white-space: nowrap; width: 1%; }
.fields .ftype { color: #334e68; }
.bitfield { color: #829ab1; }

.params { margin: 8px 0; }
.params th, .params td {
    border-top: 1px solid #edf1f5;
    padding: 5px 8px;
    text-align: left;
    vertical-align: top;
}
.params th { color: #52606d; font-size: 13px; }
.params .pname { white-space: nowrap; width: 1%; }
.params .pname code { background: none; }
.dir { color: #829ab1; font-size: 12px; margin-left: 3px; }

.ret, .note {
    margin: 10px 0;
    padding: 7px 12px;
    border-left: 3px solid #2f80c8;
    background: #f0f7ff;
}
.note {
    border-left-color: #d9a300;
    background: #fff8e6;
}
.ret .label, .note .label {
    margin-right: 7px;
    font-weight: 600;
    color: #1d5f99;
}
.note .label { color: #8a6400; }

.anchor { color: #b0bec5; margin-right: 6px; }
.anchor:hover { color: #0b63a8; text-decoration: none; }

code {
    padding: 0 3px;
    background: #f1f4f8;
    color: #243b53;
    font-family: Consolas, "Courier New", monospace;
    font-size: 13px;
}
pre code { background: none; padding: 0; }
pre.sig code, pre.decl code { background: none; }

.footer {
    margin: 30px 0 10px 0;
    color: #7b8794;
    font-size: 13px;
    text-align: center;
}

.intro {
    margin-bottom: 18px;
    padding: 4px 18px;
}
.intro h2 { border-bottom: none; margin-top: 18px; }
.page-list { margin: 0 0 18px 0; }
.page-list th, .page-list td {
    border-top: 1px solid #e4e9f0;
    padding: 8px 12px;
    text-align: left;
    vertical-align: top;
}
.page-list th {
    background: #eef2f7;
    color: #52606d;
    font-size: 13px;
}
.page-list td.name-cell {
    white-space: nowrap;
    font-family: Consolas, "Courier New", monospace;
    font-size: 14px;
}
.muted { color: #829ab1; }
"""


def note_brief(notes, kind, name):
    return notes.get(kind, {}).get(name, {}).get("brief", "")


def topbar(current_key, pages):
    links = []
    for page in pages:
        cls = ' class="current"' if page["key"] == current_key else ""
        links.append(
            '<a href="%s.html"%s>%s</a>'
            % (page["key"], cls, e(page["file"]))
        )
    return (
        '<div class="topbar"><div class="topbar-inner">'
        '<a class="brand" href="index.html">SDLGUI</a>'
        '<span class="toplinks">%s</span>'
        "</div></div>" % "".join(links)
    )


GROUP_TOC_LABELS = {
    "init": "Getting Started",
    "window": "Windows",
    "frame": "Events and Frames",
    "mouse": "Mouse and Wheel",
    "config": "Configuration",
    "font": "Fonts",
    "icon": "Icons",
    "base": "Alignment and Events",
    "layout": "Layout Basics",
    "draft": "Drawing Drafts",
    "bbox": "Hit Testing",
    "button": "Buttons and Switches",
    "selector": "Selectors and Tabs",
    "progress": "Progress and Sliders",
    "item": "Items and Lists",
    "menu": "Menus",
    "table": "Tables",
    "controller": "Gamepad Pointer",
}

PAGE_CSS = """\
body {
    margin: 0 auto;
    padding: 14px 24px 40px;
    max-width: 1040px;
    background: #ffffff;
    color: #1f2933;
    font-family: "Segoe UI", "Microsoft YaHei", "PingFang SC", Simsun, Arial, sans-serif;
    font-size: 15px;
    line-height: 1.7;
}
a { color: #0b63a8; text-decoration: none; }
a:hover { color: #0000cc; text-decoration: underline; }
h1 {
    margin: 8px 0 4px;
    color: #102a43;
    font-size: 26px;
}
h2 {
    margin: 24px 0 8px;
    padding-bottom: 4px;
    border-bottom: 1px solid #d9e2ec;
    color: #102a43;
    font-size: 18px;
}
h3 {
    margin: 14px 0 3px;
    color: #243b53;
    font-size: 15px;
}
p { margin: 6px 0; }
ul, ol { margin: 6px 0 6px 22px; padding: 0; }
li { margin: 2px 0; }
.breadcrumb {
    margin-bottom: 4px;
    color: #829ab1;
    font-size: 13px;
}
.meta {
    margin: 0 0 12px;
    color: #627d98;
    font-size: 13px;
}
.kind {
    display: inline-block;
    margin-right: 6px;
    padding: 0 6px;
    background: #e4eaf1;
    color: #486581;
    font-size: 12px;
    line-height: 20px;
}
.count {
    display: inline-block;
    margin-left: 6px;
    padding: 0 7px;
    background: #e4eaf1;
    color: #486581;
    font-size: 12px;
    font-weight: normal;
    line-height: 20px;
}
pre {
    margin: 10px 0;
    padding: 10px 12px;
    background: #eef4fa;
    border-left: 4px solid #0b63a8;
    overflow: auto;
}
pre code {
    display: block;
    padding: 0;
    background: none;
    color: #243b53;
    font-family: Consolas, "Courier New", monospace;
    font-size: 13px;
    line-height: 1.55;
    white-space: pre-wrap;
    word-wrap: break-word;
}
code {
    padding: 0 3px;
    background: #f1f4f8;
    color: #243b53;
    font-family: Consolas, "Courier New", monospace;
    font-size: 13px;
}
table {
    width: 100%;
    margin: 8px 0;
    border-collapse: collapse;
}
th, td {
    border: 1px solid #d9e2ec;
    padding: 5px 8px;
    text-align: left;
    vertical-align: top;
}
th {
    background: #eef2f7;
    color: #52606d;
    font-size: 13px;
}
.symbol-table td:first-child {
    white-space: nowrap;
    font-family: Consolas, "Courier New", monospace;
}
.member-type {
    margin: 0 0 4px;
    color: #627d98;
}
.member-type code { background: none; padding: 0; }
.ret, .note {
    margin: 10px 0;
    padding: 7px 12px;
    border-left: 3px solid #2f80c8;
    background: #f0f7ff;
}
.note {
    border-left-color: #d9a300;
    background: #fff8e6;
}
.ret .label, .note .label {
    margin-right: 6px;
    font-weight: 600;
    color: #1d5f99;
}
.note .label { color: #8a6400; }
.footer {
    margin-top: 30px;
    padding-top: 8px;
    border-top: 1px solid #e4e9f0;
    color: #829ab1;
    font-size: 13px;
}
.tips {
    margin: 8px 0 0;
    padding-left: 20px;
    color: #3e4c59;
}
.tips li { margin: 3px 0; }
.pagehead { margin-bottom: 12px; }
.subtitle {
    margin: 0 0 8px;
    color: #52606d;
    font-size: 16px;
}
.lead { margin: 0 0 8px; }
.muted { color: #829ab1; }
.dir {
    margin-left: 3px;
    color: #829ab1;
    font-size: 12px;
}
"""


def plain_text(value):
    """把一小段说明 HTML 变成表格里可用的纯文本。"""
    return one_line(html.unescape(re.sub(r"<[^>]+>", " ", value or "")))


def as_paragraph(text):
    text = (text or "").strip()
    if not text:
        return ""
    if text.startswith(("<p", "<div", "<ul", "<ol", "<table", "<pre")):
        return text
    return "<p>%s</p>" % text


def breadcrumb(items):
    parts = []
    for label, href in items:
        if href is None:
            parts.append(e(label))
        else:
            parts.append('<a href="%s">%s</a>' % (e(href), e(label)))
    return '<div class="breadcrumb">%s</div>' % " / ".join(parts)


def page_template(title, body, css_href="style.css"):
    return "\n".join([
        DOCTYPE,
        '<html lang="zh-CN"><head>',
        '<meta http-equiv="Content-Type" content="text/html; charset=utf-8">',
        "<title>%s</title>" % e(title),
        '<link rel="stylesheet" href="%s">' % css_href,
        "</head><body>",
        body,
        "</body></html>",
    ])


def symbol_kind_label(sym):
    return KIND_LABELS.get(sym["kind"], sym["kind"])


def symbol_line(sym):
    return int(sym["item"].get("line", 0) or 0)


def function_brief(item, notes, source_lines):
    member = item["member"]
    brief_el = member.find("briefdescription")
    if has_text(brief_el):
        return render_description(brief_el)
    note = note_brief(notes, "functions", item["name"])
    if note:
        return "<p>%s</p>" % note
    location = member.find("location")
    if location is not None:
        comment = field_comment(source_lines, int(location.get("line")))
        if comment:
            return "<p>%s</p>" % e(comment)
    return ""


def type_brief(item, notes, source_lines):
    kind = "macros" if item["kind"] == "define" else "types"
    note = note_brief(notes, kind, item["name"])
    if note:
        return "<p>%s</p>" % note
    line = int(item.get("line", 0) or 0)
    if line:
        comment = field_comment(source_lines, line)
        if comment:
            return "<p>%s</p>" % e(comment)
    return ""


def make_symbol(page, group_id, group_title, item, notes, source_lines):
    kind = item["kind"]
    if kind == "function":
        brief = function_brief(item, notes, source_lines)
    else:
        brief = type_brief(item, notes, source_lines)
    decl_override = None
    if kind == "define":
        decl_override = notes.get("macros", {}).get(
            item["name"], {}).get("decl")
    return {
        "page": page,
        "group_id": group_id,
        "group_title": group_title,
        "kind": kind,
        "name": item["name"],
        "item": item,
        "brief": brief,
        "brief_plain": plain_text(brief) if brief else "—",
        "href": "%s/%s.html" % (page["key"], item["name"]),
        "local": "%s.html" % item["name"],
        "decl_override": decl_override,
    }


def build_groups(page, data, notes, source_lines):
    groups = []
    for group_id, group_title, _prefixes in page["groups"]:
        symbols = []
        for item in data["grouped_types"][group_id]:
            symbols.append(make_symbol(
                page, group_id, group_title, item, notes, source_lines))
        for item in data["grouped_functions"][group_id]:
            symbols.append(make_symbol(
                page, group_id, group_title, item, notes, source_lines))
        for item in data["grouped_defines"][group_id]:
            symbols.append(make_symbol(
                page, group_id, group_title, item, notes, source_lines))
        if symbols:
            groups.append({
                "id": group_id,
                "title": group_title,
                "symbols": symbols,
            })
    return groups


def struct_declaration(item):
    lines = ["typedef struct %s {" % item["name"]]
    for field in item["fields"]:
        bitfield = ":%s" % field["bitfield"] if field["bitfield"] else ""
        separator = "" if field["type"].endswith("*") else " "
        line = "    %s%s%s%s;" % (
            field["type"], separator, field["name"], bitfield)
        if field["desc"]:
            line += "  /* %s */" % field["desc"]
        lines.append(line)
    lines.append("} %s;" % item["name"])
    return "\n".join(lines)


def enum_declaration(item):
    lines = ["typedef enum {"]
    for value in item["values"]:
        init = " = %s" % value["init"] if value["init"] else ""
        lines.append("    %s%s," % (value["name"], init))
    lines.append("} %s;" % item["name"])
    return "\n".join(lines)


def symbol_declaration(sym):
    if sym.get("decl_override"):
        return sym["decl_override"]
    kind = sym["kind"]
    item = sym["item"]
    if kind == "function":
        return item["signature"]
    if kind in ("typedef", "define"):
        return item["decl"]
    if kind == "struct":
        return struct_declaration(item)
    if kind == "enum":
        return enum_declaration(item)
    return ""


def render_para_without_sections(para):
    """渲染 para，但跳过其中的参数表和返回值/注意块。"""
    parts = []
    if para.text:
        parts.append(e(normalize_text(para.text)))
    for child in para:
        if child.tag in ("parameterlist", "simplesect"):
            pass
        elif child.tag in BLOCK_TAGS:
            parts.append(render_block(child))
        else:
            parts.append(render_inline(child))
        if child.tail:
            parts.append(e(normalize_text(child.tail)))
    return "".join(parts).strip()


def render_prose(detail):
    parts = []
    for child in detail:
        if child.tag == "para":
            inner = render_para_without_sections(child)
            if inner:
                parts.append("<p>%s</p>" % inner)
        elif child.tag in ("itemizedlist", "orderedlist",
                           "programlisting", "verbatim"):
            parts.append(render_block(child))
    return "".join(parts)


def collect_params(detail):
    params = []
    for plist in detail.iter("parameterlist"):
        if plist.get("kind", "param") != "param":
            continue
        for item in plist.findall("parameteritem"):
            names = []
            for pname in item.iter("parametername"):
                names.append({
                    "name": element_text(pname),
                    "direction": pname.get("direction", ""),
                })
            desc_el = item.find("parameterdescription")
            desc = strip_para(render_mixed(desc_el)).strip() \
                if desc_el is not None else ""
            params.append({"names": names, "desc": desc})
    return params


def collect_simplesects(detail):
    returns = []
    notices = []
    for section in detail.iter("simplesect"):
        kind = section.get("kind", "note")
        inner = strip_para(render_mixed(section)).strip()
        if not inner:
            continue
        if kind == "return":
            returns.append(inner)
        elif kind in ("note", "warning", "see"):
            notices.append((kind, inner))
    return returns, notices


def function_detail(member):
    detail = member.find("detaileddescription")
    if detail is None:
        return "", [], [], []
    return (
        render_prose(detail),
        collect_params(detail),
        *collect_simplesects(detail),
    )


def render_notice(kind, text):
    labels = {"note": "注意", "warning": "警告", "see": "参见"}
    return '<div class="note"><span class="label">%s</span>%s</div>' % (
        e(labels.get(kind, kind)), text)


def render_symbol_table(symbols, prefix):
    rows = ['<table class="symbol-table"><tr>'
            '<th>名称</th><th>类型</th><th>说明</th></tr>']
    for sym in symbols:
        rows.append(
            '<tr><td><a href="%s%s.html">%s</a></td><td>%s</td><td>%s</td></tr>'
            % (
                e(prefix), e(sym["name"]), e(sym["name"]),
                e(symbol_kind_label(sym)), e(sym["brief_plain"]),
            )
        )
    rows.append("</table>")
    return "".join(rows)


def render_symbol_page(sym, notes, source_lines):
    page = sym["page"]
    kind = sym["kind"]
    name = sym["name"]
    item = sym["item"]
    title = name
    crefs = [("SDLGUI 参考手册", "../index.html"),
             (page["file"], "../%s.html" % page["key"])]
    if sym["group_title"]:
        crefs.append((sym["group_title"],
                      "group-%s.html" % sym["group_id"]))
    crefs.append((name, None))

    body = [breadcrumb(crefs)]
    body.append("<h1>%s</h1>" % e(name))

    meta = ['<span class="kind">%s</span>' % e(symbol_kind_label(sym))]
    meta.append('<a href="../%s.html">%s</a>' % (
        e(page["key"]), e(page["file"])))
    if sym["group_title"]:
        meta.append('<a href="group-%s.html">%s</a>' % (
            e(sym["group_id"]), e(sym["group_title"])))
    line = symbol_line(sym)
    if line:
        meta.append("定义于 <code>%s:%d</code>" % (e(page["file"]), line))
    body.append('<p class="meta">%s</p>' % " · ".join(meta))

    if sym["brief"]:
        body.append(sym["brief"])

    body.append('<pre class="language-c"><code>%s</code></pre>'
                % e(symbol_declaration(sym)))

    if kind == "function":
        prose, params, returns, notices = function_detail(item["member"])
        if prose:
            body.append("<h2>说明</h2>%s" % prose)
        if params:
            body.append("<h2>参数</h2>")
            for param in params:
                names = ", ".join(
                    e(p["name"]) + (
                        ' <span class="dir">%s</span>' % e(p["direction"])
                        if p["direction"] else ""
                    )
                    for p in param["names"]
                )
                body.append("<h3>%s</h3>" % names)
                body.append(as_paragraph(param["desc"]))
        if returns:
            body.append("<h2>返回值</h2>")
            for text in returns:
                body.append(as_paragraph(text))
        for kind_name, text in notices:
            body.append(render_notice(kind_name, text))

    elif kind == "struct":
        if item["fields"]:
            body.append("<h2>成员</h2>")
            for field in item["fields"]:
                field_name = field["name"]
                if field["bitfield"]:
                    field_name += ":%s" % field["bitfield"]
                body.append("<h3>%s</h3>" % e(field_name))
                body.append(
                    '<p class="member-type"><code>%s</code></p>'
                    % e(field["type"]))
                if field["desc"]:
                    body.append("<p>%s</p>" % e(field["desc"]))

    elif kind == "enum":
        if item["values"]:
            body.append("<h2>枚举值</h2>")
            body.append('<table><tr><th>枚举值</th><th>值</th></tr>')
            for value in item["values"]:
                body.append(
                    '<tr><td><code>%s</code></td><td>%s</td></tr>'
                    % (e(value["name"]), e(value["init"]) if value["init"] else "")
                )
            body.append("</table>")

    footer = ['<a href="../index.html">SDLGUI 参考手册</a>',
              '<a href="../%s.html">%s</a>' % (
                  e(page["key"]), e(page["file"]))]
    if sym["group_title"]:
        footer.append('<a href="group-%s.html">%s</a>' % (
            e(sym["group_id"]), e(sym["group_title"])))
    body.append('<div class="footer">%s</div>' % " · ".join(footer))
    return page_template(title, "\n".join(body), "../style.css")


def render_header_page(page, groups, notes):
    meta = notes.get("headers", {}).get(page["key"], {})
    title = meta.get("title", page["file"])
    window_title = meta.get("chm_label", page["file"])
    subtitle = meta.get("subtitle", "")
    lead = meta.get("lead", "")
    tips = meta.get("tips", [])

    body = [breadcrumb([("SDLGUI 参考手册", "index.html"), (title, None)])]
    body.append("<h1>%s</h1>" % e(title))
    if subtitle:
        body.append('<p class="subtitle">%s</p>' % subtitle)
    if lead:
        body.append('<p class="lead">%s</p>' % lead)
    if tips:
        body.append('<ul class="tips">')
        for tip in tips:
            body.append("<li>%s</li>" % tip)
        body.append("</ul>")

    if len(groups) > 1 or (groups and groups[0]["title"]):
        body.append("<h2>分组</h2>")
        body.append('<table class="symbol-table"><tr>'
                    "<th>分组</th><th>符号数</th></tr>")
        for group in groups:
            body.append(
                '<tr><td><a href="%s/group-%s.html">%s</a></td>'
                "<td>%d</td></tr>"
                % (e(page["key"]), e(group["id"]), e(group["title"]),
                   len(group["symbols"]))
            )
        body.append("</table>")
    else:
        for group in groups:
            body.append(render_symbol_table(
                group["symbols"], page["key"] + "/"))

    body.append('<div class="footer"><a href="index.html">SDLGUI 参考手册</a>'
                "</div>")
    return page_template(window_title, "\n".join(body), "style.css")


def render_group_page(page, group, notes):
    label = GROUP_TOC_LABELS.get(group["id"], group["id"])
    body = [breadcrumb([
        ("SDLGUI 参考手册", "../index.html"),
        (page["file"], "../%s.html" % page["key"]),
        (group["title"], None),
    ])]
    body.append("<h1>%s</h1>" % e(group["title"]))
    body.append('<p class="lead">本组共 %d 个符号。</p>'
                % len(group["symbols"]))
    body.append(render_symbol_table(group["symbols"], ""))
    body.append('<div class="footer"><a href="../index.html">SDLGUI 参考手册</a>'
                ' · <a href="../%s.html">%s</a></div>'
                % (e(page["key"]), e(page["file"])))
    return page_template(label, "\n".join(body), "../style.css")


QUICKSTART = """\
#include <SDL3/SDL.h>
#include <sdlgui/sdlgui.h>

int main(void){
    sdlgui_init("SDLGUI",640,480,NULL,NULL,"sdlgui");
    widget_progress_create(
        NULL,200.0f,ALIGN_POS_CENTER,ALIGN_SIZE_FIXED,0.6f
    );
    int running=1;
    SDL_Event event;
    while(running){
        while(SDL_PollEvent(&event)){
            if(!sdlgui_handle_event(&event)){
                running=0;
            }
        }
        sdlgui_render_frame();
    }
    sdlgui_quit();
    return 0;
}
"""


def render_home(notes, pages, page_data):
    meta = notes.get("index", {})
    title = meta.get("title", "SDLGUI 参考手册")
    window_title = meta.get("chm_title", "SDLGUI Reference")
    lead = meta.get("lead", "")
    tips = meta.get("tips", [])

    body = ["<h1>%s</h1>" % e(title)]
    if lead:
        body.append('<p class="lead">%s</p>' % lead)
    if tips:
        body.append('<ul class="tips">')
        for tip in tips:
            body.append("<li>%s</li>" % tip)
        body.append("</ul>")

    body.append("<h2>模块</h2>")
    body.append('<table class="symbol-table"><tr>'
                "<th>头文件</th><th>内容</th><th>规模</th></tr>")
    for page in pages:
        data = page_data[page["key"]]
        meta_page = notes.get("headers", {}).get(page["key"], {})
        subtitle = meta_page.get("subtitle", "")
        counts = []
        if data["types"]:
            counts.append("%d 个类型" % len(data["types"]))
        if data["functions"]:
            counts.append("%d 个函数" % len(data["functions"]))
        if data["defines"]:
            counts.append("%d 个宏" % len(data["defines"]))
        body.append(
            '<tr><td><a href="%s.html">%s</a></td><td>%s</td><td>%s</td></tr>'
            % (e(page["key"]), e(page["file"]), subtitle, " · ".join(counts))
        )
    body.append("</table>")

    body.append("<h2>快速开始</h2>")
    body.append('<pre class="language-c"><code>%s</code></pre>'
                % e(QUICKSTART))
    body.append("<p>使用 <code>#include &lt;sdlgui/sdlgui.h&gt;</code> 并链接 "
                "<code>-lsdlgui</code>；<code>sdlgui.h</code> 会包含全部公开布局"
                "和控件接口。</p>")
    body.append('<div class="footer">由 tools/docgen/gen_docs.py 生成；'
                '打开任意函数或结构体页面查看详情。</div>')
    return page_template(window_title, "\n".join(body), "style.css")


def write_hhp(out_dir, files, notes):
    meta = notes.get("index", {})
    title = meta.get("chm_title", "SDLGUI Reference")
    lines = [
        "[OPTIONS]",
        "Title=%s" % title,
        "Default topic=html/index.html",
        "Compiled file=SDLGUI.chm",
        "Contents file=toc.hhc",
        "Index file=sdlgui.hhk",
        "Language=0x804",
        "Display compile progress=No",
        "Full-text search=Yes",
        "",
        "[FILES]",
    ]
    lines.extend(files)
    (out_dir / "sdlgui.hhp").write_text("\n".join(lines) + "\n", encoding="utf-8")


def toc_node(name, local, children=None):
    return {"name": name, "local": local, "children": children or []}


def render_toc(nodes):
    lines = ["<UL>"]
    for node in nodes:
        lines.append("<LI><OBJECT type=\"text/sitemap\">")
        lines.append('<param name="Name" value="%s">' % e(node["name"]))
        lines.append('<param name="Local" value="%s">' % e(node["local"]))
        lines.append("</OBJECT>")
        if node["children"]:
            lines.append(render_toc(node["children"]))
    lines.append("</UL>")
    return "\n".join(lines)


def write_hhc(out_dir, pages, groups_by_key, notes):
    nodes = [toc_node("Overview", "html/index.html")]
    for page in pages:
        meta = notes.get("headers", {}).get(page["key"], {})
        label = meta.get("chm_label", page["file"])
        groups = groups_by_key[page["key"]]
        header = toc_node(label, "html/%s.html" % page["key"])
        if len(groups) == 1 and not groups[0]["title"]:
            header["children"] = [
                toc_node(sym["name"], "html/%s/%s.html" % (
                    page["key"], sym["name"]))
                for sym in groups[0]["symbols"]
            ]
        else:
            for group in groups:
                group_label = GROUP_TOC_LABELS.get(
                    group["id"], group["id"])
                children = [
                    toc_node(sym["name"], "html/%s/%s.html" % (
                        page["key"], sym["name"]))
                    for sym in group["symbols"]
                ]
                header["children"].append(toc_node(
                    group_label,
                    "html/%s/group-%s.html" % (page["key"], group["id"]),
                    children,
                ))
        nodes.append(header)

    document = "\n".join([
        '<!DOCTYPE HTML PUBLIC "-//IETF//DTD HTML//EN">',
        "<HTML><HEAD>",
        '<meta name="GENERATOR" content="SDLGUI docgen">',
        "</HEAD><BODY>",
        render_toc(nodes),
        "</BODY></HTML>",
        "",
    ])
    (out_dir / "toc.hhc").write_text(document, encoding="utf-8")


def write_hhk(out_dir, pages, groups_by_key, notes):
    entries = []
    for page in pages:
        meta = notes.get("headers", {}).get(page["key"], {})
        entries.append((
            meta.get("chm_label", page["file"]),
            "html/%s.html" % page["key"],
        ))
        for group in groups_by_key[page["key"]]:
            if group["title"]:
                entries.append((
                    GROUP_TOC_LABELS.get(group["id"], group["id"]),
                    "html/%s/group-%s.html" % (page["key"], group["id"]),
                ))
            for sym in group["symbols"]:
                entries.append((
                    sym["name"],
                    "html/%s/%s.html" % (page["key"], sym["name"]),
                ))

    entries.sort(key=lambda entry: entry[0].lower())
    items = []
    for name, local in entries:
        items.append("<LI><OBJECT type=\"text/sitemap\">")
        items.append('<param name="Name" value="%s">' % e(name))
        items.append('<param name="Local" value="%s">' % e(local))
        items.append("</OBJECT>")

    document = "\n".join([
        '<!DOCTYPE HTML PUBLIC "-//IETF//DTD HTML//EN">',
        "<HTML><HEAD>",
        '<meta name="GENERATOR" content="SDLGUI docgen">',
        "</HEAD><BODY>",
        "<UL>",
        *items,
        "</UL>",
        "</BODY></HTML>",
        "",
    ])
    (out_dir / "sdlgui.hhk").write_text(document, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xml", required=True, help="Doxygen XML 输出目录")
    parser.add_argument("--out", default="docs", help="文档输出目录")
    parser.add_argument("--notes", required=True, help="补充说明 TOML")
    parser.add_argument("headers", nargs="+", help="参与生成的头文件")
    args = parser.parse_args()

    xml_dir = Path(args.xml)
    out_dir = Path(args.out)
    html_dir = out_dir / "html"

    if not (xml_dir / "index.xml").exists():
        print("错误：%s 里没有 index.xml，先运行 doxygen" % xml_dir,
              file=sys.stderr)
        return 1

    notes = tomllib.loads(Path(args.notes).read_text(encoding="utf-8"))
    header_paths = {Path(path).name: Path(path) for path in args.headers}

    index = ET.parse(xml_dir / "index.xml").getroot()
    file_refs = {
        compound.findtext("name"): compound.get("refid")
        for compound in index.findall("compound")
        if compound.get("kind") == "file"
    }

    if html_dir.exists():
        shutil.rmtree(html_dir)
    html_dir.mkdir(parents=True)

    page_data = {}
    groups_by_key = {}
    source_lines = {}
    for page in PAGES:
        if page["file"] not in file_refs:
            print("错误：Doxygen XML 里没有 %s" % page["file"], file=sys.stderr)
            return 1
        if page["file"] not in header_paths:
            print("错误：没有传入 %s" % page["file"], file=sys.stderr)
            return 1
        page_data[page["key"]] = collect_page(
            xml_dir,
            file_refs[page["file"]],
            page,
            notes,
            header_paths[page["file"]],
        )
        source_lines[page["key"]] = header_paths[page["file"]].read_text(
            encoding="utf-8").splitlines()
        groups_by_key[page["key"]] = build_groups(
            page,
            page_data[page["key"]],
            notes,
            source_lines[page["key"]],
        )

    html_files = ["html/index.html", "html/style.css"]
    (html_dir / "style.css").write_text(PAGE_CSS, encoding="utf-8")
    (html_dir / "index.html").write_text(
        render_home(notes, PAGES, page_data), encoding="utf-8")

    symbol_pages = 0
    for page in PAGES:
        key = page["key"]
        groups = groups_by_key[key]
        header_file = html_dir / (key + ".html")
        header_file.write_text(
            render_header_page(page, groups, notes), encoding="utf-8")
        html_files.append("html/%s.html" % key)

        page_dir = html_dir / key
        page_dir.mkdir(parents=True, exist_ok=True)
        for group in groups:
            if group["title"]:
                group_file = page_dir / ("group-%s.html" % group["id"])
                group_file.write_text(
                    render_group_page(page, group, notes), encoding="utf-8")
                html_files.append("html/%s/group-%s.html" % (key, group["id"]))
            for sym in group["symbols"]:
                symbol_file = page_dir / (sym["name"] + ".html")
                symbol_file.write_text(
                    render_symbol_page(sym, notes, source_lines[key]),
                    encoding="utf-8")
                html_files.append("html/%s/%s.html" % (key, sym["name"]))
                symbol_pages += 1

    write_hhp(out_dir, html_files, notes)
    write_hhc(out_dir, PAGES, groups_by_key, notes)
    write_hhk(out_dir, PAGES, groups_by_key, notes)

    for page in PAGES:
        data = page_data[page["key"]]
        groups = groups_by_key[page["key"]]
        count = sum(len(group["symbols"]) for group in groups)
        print("%-12s %2d 类型  %2d 函数  %2d 宏 -> %3d 个符号页面"
              % (page["file"], len(data["types"]), len(data["functions"]),
                 len(data["defines"]), count))
    print("共 %d 个符号页面，%d 个 HTML 文件" % (symbol_pages, len(html_files)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
