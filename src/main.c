#define FUSE_USE_VERSION 35
#include <cuse_lowlevel.h>
#include <opusfile.h>

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>

#define MAX_READ_BYTES (32 * 1024)
#define DECODE_FRAMES 1024

struct pcm_format {
    uint32_t version;
    uint32_t sample_rate;
    uint32_t channels;
    uint32_t encoding;
};

#define GET_FORMAT _IOR('O', 1, struct pcm_format)

_Static_assert(sizeof(struct pcm_format) == 16, "PCM format ABI");
_Static_assert(sizeof(float) == 4 && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__,
               "PCM requires little-endian float32");

struct stream {
    OggOpusFile *decoder;
    float pcm[DECODE_FRAMES * 2];
    size_t cursor;
    size_t available;
    int eof;
    int failed;
};

static void free_stream(struct stream *stream)
{
    if (stream->decoder)
        op_free(stream->decoder);
    free(stream);
}

static void decoder_open(fuse_req_t req, struct fuse_file_info *fi)
{
    if ((fi->flags & O_ACCMODE) != O_RDONLY) {
        fuse_reply_err(req, EACCES);
        return;
    }
    struct stream *stream = calloc(1, sizeof(*stream));
    if (!stream) {
        fuse_reply_err(req, ENOMEM);
        return;
    }
    fi->fh = (uintptr_t)stream;
    fi->nonseekable = 1;
    if (fuse_reply_open(req, fi) != 0)
        free_stream(stream);
}

static void decoder_read(fuse_req_t req, size_t size, off_t off,
                         struct fuse_file_info *fi)
{
    (void)off; /* This is a stream. The cursor belongs to the open handle. */
    struct stream *stream = (struct stream *)(uintptr_t)fi->fh;
    char out[MAX_READ_BYTES];
    size_t written = 0;
    int error = 0;

    if (size > sizeof(out))
        size = sizeof(out);
    while (written < size && !stream->eof && !stream->failed) {
        if (stream->cursor == stream->available) {
            if (!stream->decoder) {
                stream->decoder = op_open_file(fuse_req_userdata(req), &error);
                if (!stream->decoder) {
                    stream->failed = 1;
                    break;
                }
            }

            int frames = op_read_float_stereo(stream->decoder, stream->pcm,
                                              DECODE_FRAMES * 2);
            if (frames <= 0) {
                stream->eof = frames == 0;
                stream->failed = frames < 0;
                error = frames;
                break;
            }
            stream->cursor = 0;
            stream->available = (size_t)frames * 2 * sizeof(float);
        }

        size_t count = stream->available - stream->cursor;
        if (count > size - written)
            count = size - written;
        memcpy(out + written, (const char *)stream->pcm + stream->cursor,
               count);
        stream->cursor += count;
        written += count;
    }

    if (error)
        fprintf(stderr, "libopusfile: %d\n", error);
    if (stream->failed && !written && size)
        fuse_reply_err(req, EIO);
    else
        fuse_reply_buf(req, out, written);
}

static void decoder_release(fuse_req_t req, struct fuse_file_info *fi)
{
    free_stream((struct stream *)(uintptr_t)fi->fh);
    fuse_reply_err(req, 0);
}

static void decoder_ioctl(fuse_req_t req, int cmd, void *arg,
                          struct fuse_file_info *fi, unsigned flags,
                          const void *in, size_t in_size, size_t out_size)
{
    (void)arg;
    (void)fi;
    (void)flags;
    (void)in;
    const struct pcm_format format = {1, 48000, 2, 1};

    if ((unsigned int)cmd != GET_FORMAT)
        fuse_reply_err(req, ENOTTY);
    else if (in_size != 0 || out_size != sizeof(format))
        fuse_reply_err(req, EINVAL);
    else
        fuse_reply_ioctl(req, 0, &format, sizeof(format));
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: opus-cuse DEVICE FILE.opus\n");
        return 1;
    }

    char device[sizeof("DEVNAME=") + 64];

    int length = snprintf(device, sizeof(device), "DEVNAME=%s", argv[1]);
    if (length <= (int)strlen("DEVNAME=") || (size_t)length >= sizeof(device)) {
        fprintf(stderr, "invalid device name\n");
        return 1;
    }

    const char *device_info[] = {device};
    const struct cuse_info info = {
        .dev_info_argc = 1,
        .dev_info_argv = device_info,
    };
    const struct cuse_lowlevel_ops ops = {
        .open = decoder_open,
        .read = decoder_read,
        .release = decoder_release,
        .ioctl = decoder_ioctl,
    };

    // Foreground, single-threaded request handling.
    char program[] = "opus-cuse", foreground[] = "-f", single_thread[] = "-s";
    char *fuse_argv[] = {program, foreground, single_thread, NULL};

    fprintf(stderr, "Serving %s as /dev/%s\n", argv[2], argv[1]);
    return cuse_lowlevel_main(3, fuse_argv, &info, &ops, argv[2]);
}
