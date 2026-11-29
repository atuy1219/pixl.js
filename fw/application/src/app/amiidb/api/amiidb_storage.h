#ifndef AMIIDB_STORAGE_H
#define AMIIDB_STORAGE_H
#include "vfs.h"
static inline vfs_driver_t *amiidb_storage_driver(void) {
    vfs_driver_t *d=vfs_get_default_driver();
    return d && d->mounted() ? d : NULL;
}
static inline bool amiidb_storage_read(vfs_driver_t *d,const char *path,void *data,size_t size) {
    vfs_obj_t obj;
    return d && d->stat_file(path,&obj)==VFS_OK && obj.type==VFS_TYPE_REG &&
        obj.size==size && d->read_file_data(path,data,size)==(int32_t)size;
}
static inline bool amiidb_storage_write(vfs_driver_t *d,const char *path,void *data,size_t size) {
    return d && d->write_file_data(path,data,size)==(int32_t)size;
}
static inline bool amiidb_storage_remove(vfs_driver_t *d,const char *path) {
    return d && d->remove_file(path)==VFS_OK;
}
#endif
