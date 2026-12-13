from datetime import datetime
import subprocess

Import("env")

def get_firmware_specifier_build_flag():
    # Tag name on a clean tree, or TAG-dirty when there are local changes.
    # `--always` falls back to the abbreviated commit hash when no tags exist,
    # so the build never hard-fails just because the clone has no tags.
    build_version = "dev"
    try:
        ret = subprocess.run(
            ["git", "describe", "--tags", "--always", "--dirty"],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        ret.check_returncode()
        build_version = ret.stdout.strip()
    except (subprocess.CalledProcessError, FileNotFoundError):
        build_version = "dev"

    build_flag = "-D __FW_VERSION__=\\\"" + build_version + "\\\""
    print("Firmware Revision: " + build_version)
    return (build_flag)

def get_build_date_build_flag():
    build_date = datetime.now().strftime("%Y%m%d")
    build_flag = "-D __BUILD_DATE__=" + build_date
    print("Build date: " + build_date)
    return (build_flag)

env.Append(
    BUILD_FLAGS=[
        get_firmware_specifier_build_flag(),
        get_build_date_build_flag()
    ]
)
