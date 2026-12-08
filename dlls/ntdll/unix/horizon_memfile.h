/*
 * Memory behind sections that have no file
 *
 * wineserver backs a section created without a file (CreateFileMapping with
 * INVALID_HANDLE_VALUE) with a temporary file that every view maps shared.
 * Here the section is memory, and its views show that same memory: Horizon's
 * svcMapProcessMemory maps pages that are already code-mapped at a second
 * address. Pages of the section get code-mapped once, as an anchor, while
 * views use them, and each view maps its pages from the anchors, so a write
 * through one view is in every other at once. The kernel locks the section's
 * own pages while they are anchored, so reads and writes through its
 * descriptor go through the anchors there. Anchors come and go with the view
 * ranges that use them, which leaves a 32-bit process its address space when
 * views are unmapped, as DXVK intends when it unmaps what it does not need.
 *
 * horizon.c supplies the kernel operations; host tests supply stand-ins.
 */

#ifndef __WINE_HORIZON_MEMFILE_H
#define __WINE_HORIZON_MEMFILE_H

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifndef HORIZON_MEMFILE_PAGE_SIZE
#define HORIZON_MEMFILE_PAGE_SIZE ((size_t)0x1000)
#endif
#ifndef HORIZON_MEMFILE_ALLOC_PAGES
#include <malloc.h>
#define HORIZON_MEMFILE_ALLOC_PAGES(size) memalign( HORIZON_MEMFILE_PAGE_SIZE, (size) )
#define HORIZON_MEMFILE_FREE_PAGES(ptr, size) free( (ptr) )
#endif

#ifndef HORIZON_SEC_IMAGE
#define HORIZON_SEC_IMAGE 0x01000000u
#endif
#define HORIZON_SEC_FILE         0x00800000u
#define HORIZON_SEC_RESERVE      0x04000000u
#define HORIZON_SEC_COMMIT       0x08000000u
#define HORIZON_SEC_WRITECOMBINE 0x40000000u
#define HORIZON_SEC_LARGE_PAGES  0x80000000u

#ifndef HORIZON_STATUS_INVALID_PARAMETER
#define HORIZON_STATUS_INVALID_PARAMETER 0xc000000du
#endif
#define HORIZON_STATUS_INVALID_FILE_FOR_SECTION 0xc0000020u

struct horizon_memfile_ops
{
    /* Code-maps size bytes at source, which the kernel then locks, at a new
     * address; returns it and a token for unanchor, or NULL with errno set. */
    void *(*anchor)( void *source, size_t size, void **token );
    int (*unanchor)( void *addr, void *source, size_t size, void *token );
    /* Maps size bytes of an anchor at dst as well, or removes them from dst;
     * 0, or -1 with errno set. */
    int (*alias)( void *dst, void *src, size_t size );
    int (*unalias)( void *dst, void *src, size_t size );
};

struct horizon_memfile_anchor
{
    struct horizon_memfile_anchor *next;  /* in page order; anchors never overlap */
    size_t first;                         /* in pages of the section */
    size_t count;
    void *source;                         /* backing pages passed to anchor/unanchor */
    void *addr;
    void *token;
    unsigned int users;                   /* aliased view ranges using these pages */
};

struct horizon_memfile_extent
{
    struct horizon_memfile_extent *next;  /* in page order; extents never overlap */
    size_t first;                         /* in pages of the section */
    size_t count;
    unsigned char *data;                  /* allocated via HORIZON_MEMFILE_ALLOC_PAGES */
    unsigned char fresh;                  /* allocated in current map call; rolled back on failure */
};

struct horizon_memfile
{
    pthread_mutex_t mutex;
    const struct horizon_memfile_ops *ops;
    unsigned char *data;       /* SEC_COMMIT: whole section; SEC_RESERVE: NULL (extents used) */
    size_t size;               /* whole pages */
    off_t pos;                 /* shared by the descriptors duplicated from one */
    unsigned int refs;         /* its descriptor, views the server records, view ranges */
    struct horizon_memfile_anchor *anchors;
    struct horizon_memfile_extent *extents; /* SEC_RESERVE: backing pages allocated on demand */
    unsigned char *committed;  /* SEC_RESERVE: bitset (1 bit per page), set once committed */
};

/* The flags wineserver keeps for a section without a file (get_mapping_flags in
 * server/mapping.c), or 0 with *status set to the error it reports. */
static inline unsigned int horizon_anonymous_section_flags( unsigned int flags, unsigned int *status )
{
    switch (flags & (HORIZON_SEC_IMAGE | HORIZON_SEC_RESERVE | HORIZON_SEC_COMMIT | HORIZON_SEC_FILE))
    {
    case HORIZON_SEC_IMAGE:
        if (flags & (HORIZON_SEC_WRITECOMBINE | HORIZON_SEC_LARGE_PAGES)) break;
        *status = HORIZON_STATUS_INVALID_FILE_FOR_SECTION;
        return 0;
    case HORIZON_SEC_COMMIT:
        return flags;
    case HORIZON_SEC_RESERVE:
        if (flags & HORIZON_SEC_LARGE_PAGES) break;
        return flags;
    }
    *status = HORIZON_STATUS_INVALID_PARAMETER;
    return 0;
}

/* Zeroed whole pages, like a new temporary file grown to the section's size;
 * a SEC_RESERVE section starts with nothing committed and allocates backing
 * pages only when ranges are mapped or written. The caller holds the one
 * reference. */
static inline struct horizon_memfile *horizon_memfile_alloc( unsigned long long size, int reserve,
                                                             const struct horizon_memfile_ops *ops )
{
    struct horizon_memfile *file;

    if (!size || size % HORIZON_MEMFILE_PAGE_SIZE || size != (size_t)size || (off_t)size < 0)
    {
        errno = EINVAL;
        return NULL;
    }
    if (!(file = calloc( 1, sizeof(*file) )))
    {
        errno = ENOMEM;
        return NULL;
    }
    if (reserve)
    {
        size_t pages = size / HORIZON_MEMFILE_PAGE_SIZE;
        size_t bitmap_bytes = (pages + 7) / 8;

        if (!(file->committed = calloc( bitmap_bytes, 1 )))
        {
            free( file );
            errno = ENOMEM;
            return NULL;
        }
    }
    else
    {
        if (!(file->data = HORIZON_MEMFILE_ALLOC_PAGES( size )))
        {
            free( file );
            errno = ENOMEM;
            return NULL;
        }
        memset( file->data, 0, size );
    }
    pthread_mutex_init( &file->mutex, NULL );
    file->ops = ops;
    file->size = size;
    file->refs = 1;
    return file;
}

static inline void horizon_memfile_ref( struct horizon_memfile *file )
{
    pthread_mutex_lock( &file->mutex );
    file->refs++;
    pthread_mutex_unlock( &file->mutex );
}

static inline int horizon_memfile_has_anchor_in_range( const struct horizon_memfile *file, size_t first, size_t end )
{
    const struct horizon_memfile_anchor *anchor;

    for (anchor = file->anchors; anchor && anchor->first < end; anchor = anchor->next)
        if (anchor->first + anchor->count > first) return 1;
    return 0;
}

static inline void horizon_memfile_unref( struct horizon_memfile *file )
{
    const size_t page_size = HORIZON_MEMFILE_PAGE_SIZE;
    struct horizon_memfile_extent *extent, *next_extent;
    unsigned int refs;

    pthread_mutex_lock( &file->mutex );
    refs = --file->refs;
    pthread_mutex_unlock( &file->mutex );
    if (refs) return;

    /* An anchor the kernel would not remove still locks its pages, so they
     * are never handed back to the heap. */
    if (file->data)
    {
        if (!file->anchors) HORIZON_MEMFILE_FREE_PAGES( file->data, file->size );
    }
    else
    {
        for (extent = file->extents; extent; extent = next_extent)
        {
            next_extent = extent->next;
            if (!horizon_memfile_has_anchor_in_range( file, extent->first, extent->first + extent->count ))
                HORIZON_MEMFILE_FREE_PAGES( extent->data, extent->count * page_size );
            free( extent );
        }
    }
    pthread_mutex_destroy( &file->mutex );
    free( file->committed );
    free( file );
}

static inline int horizon_memfile_range_valid( const struct horizon_memfile *file, size_t offset, size_t size )
{
    return size && !(offset % HORIZON_MEMFILE_PAGE_SIZE) && !(size % HORIZON_MEMFILE_PAGE_SIZE) &&
           offset <= file->size && size <= file->size - offset;
}

/* Removes the anchors no view range uses, giving their pages back. */
static inline void horizon_memfile_trim_locked( struct horizon_memfile *file )
{
    const size_t page_size = HORIZON_MEMFILE_PAGE_SIZE;
    struct horizon_memfile_anchor **next = &file->anchors, *anchor;

    while ((anchor = *next))
    {
        if (anchor->users ||
            file->ops->unanchor( anchor->addr, anchor->source,
                                 anchor->count * page_size, anchor->token ))
        {
            next = &anchor->next;
            continue;
        }
        *next = anchor->next;
        free( anchor );
    }
}

/* Allocates backing extents for any unbacked pages in [first, end) of a
 * SEC_RESERVE section. Splits large requests on ENOMEM to cope with heap
 * fragmentation. */
static inline int horizon_memfile_ensure_backing_locked( struct horizon_memfile *file, size_t first, size_t end,
                                                         int mark_fresh )
{
    const size_t page_size = HORIZON_MEMFILE_PAGE_SIZE;
    struct horizon_memfile_extent **next = &file->extents;
    size_t page = first;

    if (file->data) return 0;

    while (page < end)
    {
        struct horizon_memfile_extent *extent;
        unsigned char *data = NULL;
        size_t stop, chunk;

        while (*next && (*next)->first + (*next)->count <= page) next = &(*next)->next;
        if (*next && (*next)->first <= page)
        {
            page = (*next)->first + (*next)->count;
            continue;
        }
        stop = *next && (*next)->first < end ? (*next)->first : end;
        chunk = stop - page;
        while (chunk)
        {
            if ((data = HORIZON_MEMFILE_ALLOC_PAGES( chunk * page_size ))) break;
            if (chunk == 1) break;
            chunk /= 2;
        }
        if (!data)
        {
            errno = ENOMEM;
            return -1;
        }
        memset( data, 0, chunk * page_size );
        if (!(extent = calloc( 1, sizeof(*extent) )))
        {
            HORIZON_MEMFILE_FREE_PAGES( data, chunk * page_size );
            errno = ENOMEM;
            return -1;
        }
        extent->first = page;
        extent->count = chunk;
        extent->data = data;
        extent->fresh = mark_fresh ? 1 : 0;
        extent->next = *next;
        *next = extent;
        next = &extent->next;
        page += chunk;
    }
    return 0;
}

static inline void horizon_memfile_keep_fresh_locked( struct horizon_memfile *file )
{
    struct horizon_memfile_extent *extent;

    for (extent = file->extents; extent; extent = extent->next) extent->fresh = 0;
}

static inline void horizon_memfile_drop_fresh_locked( struct horizon_memfile *file )
{
    const size_t page_size = HORIZON_MEMFILE_PAGE_SIZE;
    struct horizon_memfile_extent **next = &file->extents, *extent;

    while ((extent = *next))
    {
        if (!extent->fresh || horizon_memfile_has_anchor_in_range( file, extent->first, extent->first + extent->count ))
        {
            next = &extent->next;
            continue;
        }
        *next = extent->next;
        HORIZON_MEMFILE_FREE_PAGES( extent->data, extent->count * page_size );
        free( extent );
    }
}

/* Anchors the pages [first, end) that have none. Anchors made before a failure
 * stay, unused, for the caller to trim. */
static inline int horizon_memfile_anchor_locked( struct horizon_memfile *file, size_t first, size_t end )
{
    const size_t page_size = HORIZON_MEMFILE_PAGE_SIZE;
    struct horizon_memfile_anchor **next = &file->anchors, *anchor;
    struct horizon_memfile_extent *extent = file->extents;
    size_t page = first;

    while (page < end)
    {
        size_t stop;
        void *source;

        while (*next && (*next)->first + (*next)->count <= page) next = &(*next)->next;
        if (*next && (*next)->first <= page)
        {
            page = (*next)->first + (*next)->count;
            continue;
        }
        stop = *next && (*next)->first < end ? (*next)->first : end;
        if (file->data)
        {
            source = file->data + page * page_size;
        }
        else
        {
            while (extent && extent->first + extent->count <= page) extent = extent->next;
            if (!extent || extent->first > page)
            {
                errno = EINVAL;
                return -1;
            }
            if (extent->first + extent->count < stop) stop = extent->first + extent->count;
            source = extent->data + (page - extent->first) * page_size;
        }
        if (!(anchor = calloc( 1, sizeof(*anchor) )))
        {
            errno = ENOMEM;
            return -1;
        }
        anchor->first = page;
        anchor->count = stop - page;
        anchor->source = source;
        if (!(anchor->addr = file->ops->anchor( source, anchor->count * page_size, &anchor->token )))
        {
            free( anchor );
            return -1;
        }
        anchor->next = *next;
        *next = anchor;
        next = &anchor->next;
        page = stop;
    }
    return 0;
}

/* Maps (or unmaps) the section's pages [first, end) at dst, one piece per
 * anchor; *done is the first page not handled. */
static inline int horizon_memfile_alias_range_locked( struct horizon_memfile *file, void *dst, size_t first,
                                                      size_t end, int map, size_t *done )
{
    const size_t page_size = HORIZON_MEMFILE_PAGE_SIZE;
    struct horizon_memfile_anchor *anchor = file->anchors;
    size_t page = first;

    while (page < end)
    {
        size_t stop;
        void *src, *at;
        int ret;

        while (anchor && anchor->first + anchor->count <= page) anchor = anchor->next;
        if (!anchor || anchor->first > page)
        {
            errno = EINVAL;  /* a view range over pages nothing anchors */
            break;
        }
        stop = anchor->first + anchor->count < end ? anchor->first + anchor->count : end;
        src = (char *)anchor->addr + (page - anchor->first) * page_size;
        at = (char *)dst + (page - first) * page_size;
        ret = map ? file->ops->alias( at, src, (stop - page) * page_size )
                  : file->ops->unalias( at, src, (stop - page) * page_size );
        if (ret) break;
        page = stop;
    }
    *done = page;
    return page == end ? 0 : -1;
}

/* As above, putting back what was done if the kernel refuses a piece. */
static inline int horizon_memfile_alias_locked( struct horizon_memfile *file, void *dst, size_t first,
                                                size_t end, int map )
{
    size_t done, undone;
    int saved_errno;

    if (!horizon_memfile_alias_range_locked( file, dst, first, end, map, &done )) return 0;
    saved_errno = errno;
    horizon_memfile_alias_range_locked( file, dst, first, done, !map, &undone );
    errno = saved_errno;
    return -1;
}

static inline void horizon_memfile_use_locked( struct horizon_memfile *file, size_t first, size_t end, int delta )
{
    struct horizon_memfile_anchor *anchor;

    for (anchor = file->anchors; anchor && anchor->first < end; anchor = anchor->next)
    {
        if (anchor->first + anchor->count <= first) continue;
        if (delta > 0) anchor->users++;
        else if (anchor->users) anchor->users--;
    }
}

/* A new view range: anchors its pages, maps them at dst and counts the range
 * as a user of those anchors. */
static inline int horizon_memfile_map( struct horizon_memfile *file, void *dst, size_t offset, size_t size )
{
    size_t first, end;
    int ret;

    if (!horizon_memfile_range_valid( file, offset, size ))
    {
        errno = EINVAL;
        return -1;
    }
    first = offset / HORIZON_MEMFILE_PAGE_SIZE;
    end = first + size / HORIZON_MEMFILE_PAGE_SIZE;

    pthread_mutex_lock( &file->mutex );
    if (!(ret = horizon_memfile_ensure_backing_locked( file, first, end, 1 )) &&
        !(ret = horizon_memfile_anchor_locked( file, first, end )) &&
        !(ret = horizon_memfile_alias_locked( file, dst, first, end, 1 )))
    {
        horizon_memfile_keep_fresh_locked( file );
        horizon_memfile_use_locked( file, first, end, 1 );
    }
    else
    {
        int saved_errno = errno;

        horizon_memfile_trim_locked( file );
        horizon_memfile_drop_fresh_locked( file );
        errno = saved_errno;
    }
    pthread_mutex_unlock( &file->mutex );
    return ret;
}

/* The kernel side of a view range alone, for splitting ranges: their pages
 * must already be anchored and used, and use counts stay as they are. */
static inline int horizon_memfile_alias( struct horizon_memfile *file, void *dst, size_t offset, size_t size, int map )
{
    size_t first;
    int ret;

    if (!horizon_memfile_range_valid( file, offset, size ))
    {
        errno = EINVAL;
        return -1;
    }
    first = offset / HORIZON_MEMFILE_PAGE_SIZE;
    pthread_mutex_lock( &file->mutex );
    ret = horizon_memfile_alias_locked( file, dst, first, first + size / HORIZON_MEMFILE_PAGE_SIZE, map );
    pthread_mutex_unlock( &file->mutex );
    return ret;
}

/* Counts a view range as a user of its pages' anchors, or stops counting it;
 * anchors no range uses any more are removed. */
static inline void horizon_memfile_use( struct horizon_memfile *file, size_t offset, size_t size, int delta )
{
    size_t first;

    if (!horizon_memfile_range_valid( file, offset, size )) return;
    first = offset / HORIZON_MEMFILE_PAGE_SIZE;
    pthread_mutex_lock( &file->mutex );
    horizon_memfile_use_locked( file, first, first + size / HORIZON_MEMFILE_PAGE_SIZE, delta );
    if (delta < 0) horizon_memfile_trim_locked( file );
    pthread_mutex_unlock( &file->mutex );
}

/* Copies len bytes at offset, through the anchors where pages are anchored.
 * Returns 0 or -ENOMEM if a write to an unbacked SEC_RESERVE page fails. */
static inline int horizon_memfile_copy_locked( struct horizon_memfile *file, size_t offset, void *buffer,
                                               size_t len, int write )
{
    const size_t page_size = HORIZON_MEMFILE_PAGE_SIZE;
    struct horizon_memfile_anchor *anchor;
    struct horizon_memfile_extent *extent;

    if (write && !file->data && len)
    {
        size_t first = offset / page_size;
        size_t end = (offset + len - 1) / page_size + 1;

        if (horizon_memfile_ensure_backing_locked( file, first, end, 0 )) return -ENOMEM;
    }

    anchor = file->anchors;
    extent = file->extents;
    while (len)
    {
        const size_t page = offset / page_size;
        unsigned char *ptr = NULL;
        size_t stop, chunk;

        while (anchor && anchor->first + anchor->count <= page) anchor = anchor->next;
        if (anchor && anchor->first <= page)
        {
            stop = (anchor->first + anchor->count) * page_size;
            ptr = (unsigned char *)anchor->addr + (offset - anchor->first * page_size);
        }
        else if (file->data)
        {
            stop = anchor ? anchor->first * page_size : file->size;
            ptr = file->data + offset;
        }
        else
        {
            while (extent && extent->first + extent->count <= page) extent = extent->next;
            if (extent && extent->first <= page)
            {
                stop = (extent->first + extent->count) * page_size;
                if (anchor && anchor->first * page_size < stop) stop = anchor->first * page_size;
                ptr = extent->data + (offset - extent->first * page_size);
            }
            else
            {
                stop = extent ? extent->first * page_size : file->size;
                if (anchor && anchor->first * page_size < stop) stop = anchor->first * page_size;
            }
        }
        chunk = stop - offset < len ? stop - offset : len;
        if (!ptr) memset( buffer, 0, chunk );
        else if (write) memcpy( ptr, buffer, chunk );
        else memcpy( buffer, ptr, chunk );
        buffer = (char *)buffer + chunk;
        offset += chunk;
        len -= chunk;
    }
    return 0;
}

/* Reads and writes at an offset return a count or a negative errno value, and
 * leave the descriptor position alone. A section keeps the size it was
 * created with: a write past its end is cut short, and one that starts there
 * fails, as on a full disk. */
static inline ssize_t horizon_memfile_pread_locked( struct horizon_memfile *file, char *ptr, size_t len, off_t offset )
{
    size_t count;
    int err;

    if (offset < 0) return -EINVAL;
    if ((unsigned long long)offset >= file->size) return 0;
    count = file->size - offset;
    if (count > len) count = len;
    if ((err = horizon_memfile_copy_locked( file, offset, ptr, count, 0 ))) return err;
    return count;
}

static inline ssize_t horizon_memfile_pwrite_locked( struct horizon_memfile *file, const char *ptr, size_t len,
                                                     off_t offset )
{
    size_t count;
    int err;

    if (offset < 0) return -EINVAL;
    if (!len) return 0;
    if ((unsigned long long)offset >= file->size) return -ENOSPC;
    count = file->size - offset;
    if (count > len) count = len;
    if ((err = horizon_memfile_copy_locked( file, offset, (char *)ptr, count, 1 ))) return err;
    return count;
}

static inline ssize_t horizon_memfile_pread( struct horizon_memfile *file, char *ptr, size_t len, off_t offset )
{
    ssize_t ret;

    pthread_mutex_lock( &file->mutex );
    ret = horizon_memfile_pread_locked( file, ptr, len, offset );
    pthread_mutex_unlock( &file->mutex );
    return ret;
}

static inline ssize_t horizon_memfile_pwrite( struct horizon_memfile *file, const char *ptr, size_t len, off_t offset )
{
    ssize_t ret;

    pthread_mutex_lock( &file->mutex );
    ret = horizon_memfile_pwrite_locked( file, ptr, len, offset );
    pthread_mutex_unlock( &file->mutex );
    return ret;
}

/* read and write at the shared position, each one step under the lock. */
static inline ssize_t horizon_memfile_read( struct horizon_memfile *file, char *ptr, size_t len )
{
    ssize_t ret;

    pthread_mutex_lock( &file->mutex );
    if ((ret = horizon_memfile_pread_locked( file, ptr, len, file->pos )) > 0) file->pos += ret;
    pthread_mutex_unlock( &file->mutex );
    return ret;
}

static inline ssize_t horizon_memfile_write( struct horizon_memfile *file, const char *ptr, size_t len )
{
    ssize_t ret;

    pthread_mutex_lock( &file->mutex );
    if ((ret = horizon_memfile_pwrite_locked( file, ptr, len, file->pos )) > 0) file->pos += ret;
    pthread_mutex_unlock( &file->mutex );
    return ret;
}

static inline off_t horizon_memfile_seek( struct horizon_memfile *file, off_t offset, int whence )
{
    const off_t max_off = (off_t)(~0ull >> 1);
    off_t base;

    pthread_mutex_lock( &file->mutex );
    switch (whence)
    {
    case SEEK_SET: base = 0; break;
    case SEEK_CUR: base = file->pos; break;
    case SEEK_END: base = file->size; break;
    default:
        pthread_mutex_unlock( &file->mutex );
        return -EINVAL;
    }
    if ((offset > 0 && base > max_off - offset) || base + offset < 0)
    {
        pthread_mutex_unlock( &file->mutex );
        return -EINVAL;
    }
    file->pos = base + offset;
    pthread_mutex_unlock( &file->mutex );
    return base + offset;
}

/* Views and anchors depend on the size, so it never changes. */
static inline int horizon_memfile_truncate( struct horizon_memfile *file, off_t length )
{
    return length == (off_t)file->size ? 0 : -EINVAL;
}

static inline void horizon_memfile_stat( struct horizon_memfile *file, struct stat *st )
{
    memset( st, 0, sizeof(*st) );
    st->st_mode = S_IFREG | 0600;
    st->st_nlink = 1;
    st->st_size = file->size;
}

static inline int horizon_memfile_is_committed( const struct horizon_memfile *file, size_t page )
{
    return (file->committed[page >> 3] >> (page & 7)) & 1;
}

static inline void horizon_memfile_set_committed( struct horizon_memfile *file, size_t page )
{
    file->committed[page >> 3] |= (unsigned char)(1u << (page & 7));
}

/* wineserver's find_committed_range for a view of the section's bytes
 * [start, start + view_size): whether the pages from offset in the view are
 * committed, and for how many bytes that stays so. */
static inline unsigned int horizon_memfile_committed_range( struct horizon_memfile *file, unsigned long long start,
                                                            unsigned long long view_size, unsigned long long offset,
                                                            unsigned long long *size, int *committed )
{
    const size_t page_size = HORIZON_MEMFILE_PAGE_SIZE;
    size_t first_page, page, end_page;
    int state;

    if ((offset % page_size) || offset >= view_size) return HORIZON_STATUS_INVALID_PARAMETER;
    *committed = 1;
    *size = view_size - offset;
    if (!file->committed) return 0;  /* SEC_COMMIT: everything is */

    pthread_mutex_lock( &file->mutex );
    first_page = (start + offset) / page_size;
    end_page = (start + view_size) / page_size;
    state = horizon_memfile_is_committed( file, first_page );
    *committed = state;
    page = first_page + 1;
    while (page < end_page && (page & 7) && horizon_memfile_is_committed( file, page ) == state) page++;
    if (page < end_page && !(page & 7))
    {
        unsigned char full = state ? 0xff : 0x00;
        while (page + 8 <= end_page && file->committed[page >> 3] == full) page += 8;
    }
    while (page < end_page && horizon_memfile_is_committed( file, page ) == state) page++;
    *size = (unsigned long long)(page - first_page) * page_size;
    pthread_mutex_unlock( &file->mutex );
    return 0;
}

/* wineserver's add_committed_range: commits [offset, offset + size) of the view. */
static inline unsigned int horizon_memfile_add_committed( struct horizon_memfile *file, unsigned long long start,
                                                          unsigned long long view_size, unsigned long long offset,
                                                          unsigned long long size )
{
    const size_t page_size = HORIZON_MEMFILE_PAGE_SIZE;
    const unsigned long long end = offset + size;
    size_t page, end_page;

    if ((offset % page_size) || (end % page_size) || offset >= view_size || end > view_size || offset >= end)
        return HORIZON_STATUS_INVALID_PARAMETER;
    if (!file->committed) return 0;

    pthread_mutex_lock( &file->mutex );
    page = (start + offset) / page_size;
    end_page = (start + end) / page_size;
    for (; page < end_page; page++) horizon_memfile_set_committed( file, page );
    pthread_mutex_unlock( &file->mutex );
    return 0;
}

#endif  /* __WINE_HORIZON_MEMFILE_H */
