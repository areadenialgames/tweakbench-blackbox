# Where COMPUTE and its compiler are. Override from the environment.
COMPUTE=$(cd "${COMPUTE:-../compute-blackbox}" && pwd)
TOOLCHAIN=$(cd "${TOOLCHAIN:-$HOME/.jieli/toolchain}" && pwd)
