/** diskperf
2022, Simon Zolin */

#include <diskperf.h>
#include <util/aio.h>
#include <util/util.h>
#include <ffsys/queue.h>
#include <ffsys/process.h>
#include <ffsys/time.h>
#include <ffsys/std.h>
#include <ffsys/perf.h>
#include <ffsys/file.h>
#include <ffsys/timer.h>
#include <ffsys/timerqueue.h>
#include <ffsys/globals.h>
#include <ffbase/atomic.h>
#include <sys/eventfd.h>


#define DEBUG(fmt, ...)  if (g->conf.debug) fflog(fmt, ##__VA_ARGS__)

#define FATAL(expr)  echo_die(expr, __LINE__)

void echo_die(int ex, int line)
{
	if (!ex)
		return;
	fflog("error on line %L errno=%d %s"
		, line, fferr_last(), fferr_strptr(fferr_last()));
	ffps_exit(1);
}


typedef void (*handler_func)(void *param);
typedef void (*handler_io_func)(void *param, int result);

struct task {
	handler_func handler;
	void *param;
};

struct iotask {
	handler_io_func handler_io;
	fftime tstart;
	struct iocb acb;
	uint64 off;
};

struct dp_stat {
	fftime tm_start;
	uint64 nblocks;
	uint max_usec;
	uint64 avg_usec;
	uint min_usec;
	uint64 avg_submit_delay_usec, n_submit;
	uint min_queue;
};

struct conf {
	char *dev_path;
	uint block_size;
	uint queue_len;
	uint64 offset;
	uint64 increment;
	const char *offset_str;
	uint display_interval_msec;
	uint stop_sec;
	uint iteration_sec;
	u_char verbose;
	u_char debug;
};

struct diskperf {
	struct conf conf;
	void (*stats)(struct diskperf *p, const struct dp_stat *s);

	char *buf;
	aio_context_t aio;
	fffd efd;
	struct task ts_efd;
	ffkq kq;
	fftime now;
	ffvec qcb; // struct iocb*[]
	fffd fd;
	uint fin, fin2;
	uint queue_pending;

	fftimer tmr;
	struct task ts_tmr;
	fftimerqueue tq;
	fftimerqueue_node tmr_status, tmr_iter, tmr_stop;

	uint64 iter_offset, next_block, last_offset;
	struct dp_stat session;
	struct dp_stat total;
	uint max_events;
	int exit_code;
};
struct diskperf *g;

static void stats_print_row(struct diskperf *p, const struct dp_stat *s)
{
	fftime elapsed = p->now;
	fftime_sub(&elapsed, &p->total.tm_start);

	fftime sess_elapsed = p->now;
	fftime_sub(&sess_elapsed, &s->tm_start);
	uint64 ms = fftime_to_msec(&sess_elapsed);

	fflog("%12U  %12U  %12u"
		, p->last_offset / (1024*1024)
		, FFINT_DIVSAFE((s->nblocks * p->conf.block_size / (1024*1024)) * 1000, ms)
		, FFINT_DIVSAFE(s->avg_usec, s->nblocks)
		);
}

static void stats_print(struct diskperf *p, const struct dp_stat *s)
{
	fftime elapsed = p->now;
	fftime_sub(&elapsed, &p->total.tm_start);

	fftime sess_elapsed = p->now;
	fftime_sub(&sess_elapsed, &s->tm_start);
	uint64 ms = fftime_to_msec(&sess_elapsed);

	fflog("\n"
		"abs time:         %12U msec\n"
		"abs data read:    %12U MB\n"
		"op speed:         %12U op/sec\n"
		"read speed:       %12U MB/sec\n"
		"max read time:    %12u usec\n"
		"avg read time:    %12U usec\n"
		"min read time:    %12u usec\n"
		"io_submit delay:  %12U usec\n"
		"min queue:        %12u\n"
		"max recvd events: %12u\n"
		, (uint64)fftime_to_msec(&elapsed)
		, p->total.nblocks * p->conf.block_size / (1024*1024)
		, FFINT_DIVSAFE(s->nblocks * 1000, ms)
		, FFINT_DIVSAFE((s->nblocks * p->conf.block_size / (1024*1024)) * 1000, ms)
		, s->max_usec
		, FFINT_DIVSAFE(s->avg_usec, s->nblocks)
		, s->min_usec
		, FFINT_DIVSAFE(s->avg_submit_delay_usec, s->n_submit)
		, s->min_queue
		, p->max_events
		);
}

#include <dp.h>

static void on_sig(struct ffsig_info *i)
{
	FFINT_WRITEONCE(g->fin, 1);
	g->exit_code = 1;
}

#include <conf.h>

int main(int argc, char **argv)
{
	int ec = 1;
	g = dp_create();

	if (conf_read(&g->conf, argc, argv))
		goto exit;

	if (dp_prepare(g))
		goto exit;
	g->stats = (!g->conf.verbose) ? stats_print_row : stats_print;
	if (!g->conf.verbose) {
		fflog("%12s  %12s  %12s\n"
			"%12s  %12s  %12s\n"
			"%12s  %12s  %12s"
			, "Offset", "Speed", "Latency"
			, "(MB)", "(MBps)", "(usec)"
			, "---", "---", "---");
	}

	static const uint sigs[] = { SIGINT };
	ffsig_subscribe(on_sig, sigs, FF_COUNT(sigs));

	dp_run(g);
	ec = g->exit_code;

exit:
	dp_destroy(g);
	conf_destroy(&g->conf);
	return ec;
}
