# The compiler tests. Run them after scripts/build.sh with
#   lit -v test/compiler
# The variable PLANG_BUILD names the build folder, if it is not build/.
import os

import lit.formats

config.name = "plang"
config.test_format = lit.formats.ShTest(execute_external=False)
config.suffixes = [".pli"]
config.excludes = ["include"]  # texts for %INCLUDE
config.test_source_root = os.path.dirname(__file__)

root = os.path.dirname(os.path.dirname(config.test_source_root))
build = os.path.abspath(os.environ.get("PLANG_BUILD", os.path.join(root, "build")))
config.test_exec_root = os.path.join(build, "test", "compiler")
config.environment["PATH"] = os.pathsep.join(
    [os.path.join(build, "bin"), os.environ["PATH"]])
