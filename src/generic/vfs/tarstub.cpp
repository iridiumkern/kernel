#include <tar.hpp>
#include <vfs.hpp>

static vfs::fs_ops ops;

namespace vfs {
    namespace tar {
        bool tar_read(open_file_t *filedata, void* buffer, size_t size) {
            (void)filedata;
            (void)buffer;
            (void)size;
            return true;
        }

        bool tar_init(void) {
            ops.open = NULL;
            ops.read = tar_read;
            ops.write = NULL;
            ops.close = NULL;

            ops.makefile = NULL;
            ops.makefolder = NULL;
            ops.destroyfile = NULL;
            ops.destroyfolder = NULL;

            uint64_t fsid = nextfsid_grabber();
            vfs::registerfs(&fsid, &ops);

            return true;
        }
    }
}