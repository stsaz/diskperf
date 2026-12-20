/** diskperf: configuration
2022, Simon Zolin */

#include <ffbase/args.h>

#define R_DONE  100

static int conf_help(struct conf *c)
{
	static const char help[] =
"diskperf v" DSPF_VER "\n\
Usage:\n\
 diskperf [OPTIONS] DEVICE\n\
\n\
OPTIONS:\n\
 block N     Block size (=64k)\n\
 queue N     Queue length (=1)\n\
 start N     Starting offset\n\
 interval N  Interval for printing statistics, msec (=1000). 0:disable\n\
 time N      Auto-stop after, sec\n\
 iteration N Start next iteration after, sec\n\
 increment N Increment starting offset for the next iteration\n\
 verbose     Output more info\n\
 debug       Output debug info\n\
 help        Show help\n\
";
	ffstdout_write(help, FFS_LEN(help));
	return R_DONE;
}

static int conf_infile(struct conf *c, const char *s)
{
	ffmem_free(c->dev_path);
	c->dev_path = ffsz_dup(s);
	return 0;
}

/** Parse a size value with an optional K/M/G/T suffix. */
static int conf_size(const char *sz, uint64 *val)
{
	ffstr s = FFSTR_INITZ(sz);
	uint shift = 0;
	if (s.len >= 2) {
		shift = size_sfx(s.ptr[s.len - 1]);
		if (shift)
			s.len--;
	}
	uint64 i;
	if (!ffstr_to_uint64(&s, &i))
		return 1;
	*val = i << shift;
	return 0;
}

static int conf_offset(struct conf *c, const char *sz)
{
	uint64 i;
	if (conf_size(sz, &i))
		return 1;
	c->offset = i;
	return 0;
}

static int conf_block(struct conf *c, const char *sz)
{
	uint64 i;
	if (conf_size(sz, &i)
		|| i == 0 || i > ~0U)
		return 1;
	c->block_size = (uint)i;
	return 0;
}

static int conf_increment(struct conf *c, const char *sz)
{
	uint64 i;
	if (conf_size(sz, &i)
		|| i == 0)
		return 1;
	c->increment = i;
	return 0;
}

#define _(m)  (void*)(ffsize)FF_OFF(struct conf, m)
static const struct ffarg dspf_cmd_args[] = {
	{ "block",		's',	conf_block },
	{ "debug",		'1',	_(debug) },
	{ "help",		'1',	conf_help },
	{ "increment",	's',	conf_increment },
	{ "interval",	'u',	_(display_interval_msec) },
	{ "iteration",	'u',	_(iteration_sec) },
	{ "queue",		'u',	_(queue_len) },
	{ "start",		's',	conf_offset },
	{ "time",		'u',	_(stop_sec) },
	{ "verbose",	'1',	_(verbose) },
	{ "\0\1",		's',	conf_infile },
	{}
};
#undef _

static int conf_check(struct conf *c)
{
	if (!c->dev_path) {
		fflog("Please specify device path");
		return 1;
	}

	if (!(c->queue_len > 0 && c->queue_len <= 64)) {
		fflog("bad 'queue' value");
		return 1;
	}

	if ((c->block_size % 512) != 0) {
		fflog("Block size must be a multiple of 512");
		return 1;
	}

	return 0;
}

int conf_read(struct conf *c, int argc, char **argv)
{
	c->block_size = 64*1024;
	c->queue_len = 1;
	c->display_interval_msec = 1000;

	if (argc < 2) {
		conf_help(c);
		return 1;
	}

	struct ffargs a = {};
	ffstr errmsg = {};
	uint flags = FFARGS_O_PARTIAL | FFARGS_O_DUPLICATES | FFARGS_O_SKIP_FIRST;
	int r = ffargs_process_argv(&a, dspf_cmd_args, c, flags, argv, argc);
	if (r) {
		if (r == R_DONE)
			return -1;
		ffstderr_fmt("command line: '%s': %s\n", a.argv[a.argi - 1], a.error);
		return -1;
	}

	c->offset = c->offset / c->block_size;
	if (conf_check(c))
		return -1;

	return 0;
}

void conf_destroy(struct conf *c)
{
	ffmem_free(c->dev_path);
}
