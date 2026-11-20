import os

from conan import ConanFile
from conan.tools.cmake import CMakeDeps, CMakeToolchain


class Mm6rConan(ConanFile):
    name = "mm6r"
    settings = "os", "arch", "compiler", "build_type"

    def requirements(self):
        self.requires("sdl/3.4.16")
        if self.settings.os == "Linux":
            # sdl and bgfx ask for different wayland versions; use the newer.
            self.requires("wayland/1.24.0", override=True)
        # 1.146 adds an AVIF decoder (dav1d) that fails to build with MSVC
        # 14.52 and a Metal video decoder whose VideoToolbox dependency the
        # recipe does not declare; 1.129 has neither.
        self.requires("bgfx/1.129.8930-495")
        self.requires("glm/1.0.3")
        self.requires("nlohmann_json/3.12.0")
        self.requires("zlib/1.3.2")
        self.requires("spdlog/1.17.0")
        self.requires("cgltf/1.15")
        self.requires("stb/cci.20240531")
        self.requires("miniaudio/0.11.25")
        self.requires("libsmacker/1.1.1r35")
        self.requires("imgui/1.92.8")
        self.requires("doctest/2.5.3")

    def build_requirements(self):
        # shaderc compiles the bgfx shaders (shaders/*.sc) during the build.
        self.tool_requires("bgfx/1.129.8930-495", options={"tools": True})

    def generate(self):
        CMakeDeps(self).generate()
        toolchain = CMakeToolchain(self)
        bgfx_tools = self.dependencies.build["bgfx"].package_folder
        shaderc = "shaderc.exe" if self.settings_build.os == "Windows" else "shaderc"
        toolchain.variables["MM6R_SHADERC"] = os.path.join(bgfx_tools, "bin", shaderc).replace("\\", "/")
        # The C++ standard is declared only in src/CMakeLists.txt.
        toolchain.blocks.remove("cppstd")
        toolchain.user_presets_path = False
        toolchain.generate()
