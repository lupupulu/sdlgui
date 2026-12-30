"""在隔离的用户目录检查主题工具和运行时的查找规则。"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

repo = Path(__file__).resolve().parents[1]
assets = repo / "assets"


def run(*args, success=True, input=None):
    result = subprocess.run([tool, *args], env=env, cwd=home, capture_output=True,
                            text=True, input=input)
    assert (result.returncode == 0) == success, (args, result.stdout, result.stderr)
    return result.stdout


with tempfile.TemporaryDirectory() as tmp:
    home = Path(tmp)
    user = home / ".config/sdlgui"
    index = user / "theme.toml"
    system = home / "system"
    tool = shutil.copy2(repo / "build/sdlgui-theme", home)
    env = dict(os.environ, HOME=tmp, SDLGUI_THEME_PATH=str(user))

    assert not run("-l")
    run("--fix")
    for source in (assets / "default").rglob("*"):
        if source.is_file():
            assert (user / source.relative_to(assets)).read_bytes() == source.read_bytes()
    assert "low-priority = true" in index.read_text()
    config = user / "default/config.toml"
    original = config.read_text()
    config.write_text(original + "\n# keep\n")
    run("-f")
    assert config.read_text().endswith("# keep\n")
    config.write_text(original.replace('version = "0.0.4"', 'version = "0.0.0"'))
    assert not run("--list")
    run("-f")
    assert config.read_text() == original
    assert list(user.glob(".default-*.old/config.toml"))
    assert list(user.glob(".default-*.toml.bak"))

    shutil.copytree(assets / "default", system / "ocean")
    (system / "theme.toml").write_text('default = "ocean"\nwave = "ocean"\nslice = "dark"\n')
    env["SDLGUI_THEME_PATH"] = os.pathsep.join(map(str, (user, system)))
    ocean = system / "ocean/config.toml"
    assert str(ocean) in run()
    assert run("--list").splitlines() == ["default", "ocean", "wave"]
    ocean.write_text('version = "0.0.0"\n')
    assert str(config) in run()
    assert run("-l").splitlines() == ["default"]
    ocean.write_text(original)

    index.write_text(index.read_text() + 'slice = "light"\nsystem_cover = true\nblue = "ocean"\n')
    # 让默认主题与命名映射不同，防止回退掩盖解析失败。
    saved = index.read_text()
    index.write_text('default = "default"\nno_decoration = true\n[class]\npicture = "ocean"\nother = "default"\n'
                     '[app]\n"org.example.viewer" = "ocean"\nbroken = "missing"\n')
    window_env = dict(env, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software")
    window_env.pop("SDLGUI_APP_NAME", None)
    for key, app in (("class.picture", "window-check"), ("app.org.example.viewer", "window-check"),
                     ("class.other", "org.example.viewer"), ("class.picture", "broken")):
        subprocess.run([repo / "build/window-check", key, app], cwd=home, check=True, env=window_env)
    index.write_text(saved)
    before = index.read_bytes()
    run("--set", "missing", success=False)
    run("--set", success=False)
    run("--list", "--fix", success=False)
    assert index.read_bytes() == before
    run("--set", "wave")
    for line in ('default = "ocean"', 'slice = "light"', 'system_cover = true',
                 'blue = "ocean"', 'low-priority = false'):
        assert line in index.read_text()
    assert str(ocean) in run()
    run("--set", "default")
    assert str(config) in run()
    assert str(ocean) in run("--theme", "wave")
    assert str(ocean) in run("--path", str(system))
    assert "built-in" in run("--theme", "")


    # 残缺的索引可能只能部分解析，修复前必须保留原文。
    env["SDLGUI_THEME_PATH"] = str(user)
    config.write_text('version = "0.0.0"\n')
    index.write_text("default = [broken")
    run("--fix")
    assert any(p.read_text() == "default = [broken" for p in user.glob("*.toml.bak"))
    assert str(config) in run()

    # --cover-default 默认回答 N 时不改文件；确认后覆盖 default 并重写索引。
    config.write_text('version = "0.0.0"\n')
    index_before = index.read_text()
    run("--cover-default", str(user), input="\n")
    assert config.read_text() == 'version = "0.0.0"\n'
    assert index.read_text() == index_before
    run("--cover-default", str(user), input="y\n")
    assert config.read_text() == original
    covered = index.read_text()
    assert "default =" not in covered
    for line in ('low-priority = true', 'system_cover = false',
                 'no_decoration = false', 'picture = "default"'):
        assert line in covered

    # 不提供目录时覆盖搜索路径中所有主题根目录，并保留各自的其他映射。
    system_index = system / "theme.toml"
    system_index.write_text('default = "ocean"\nwave = "ocean"\nslice = "dark"\n')
    env["SDLGUI_THEME_PATH"] = os.pathsep.join(map(str, (user, system)))
    ocean.write_text('version = "0.0.0"\n')
    run("--cover-default", input="y\n")
    assert (system / "default/config.toml").read_text() == original
    assert ocean.read_text() == 'version = "0.0.0"\n'
    covered = system_index.read_text()
    assert "default =" not in covered
    assert 'wave = "ocean"' in covered
    assert 'slice = "dark"' in covered
