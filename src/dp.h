/** diskperf
2022, Simon Zolin */

static void dp_status(struct diskperf *p);
static void tasks_begin(struct diskperf *p);

struct diskperf* dp_create()
{
	struct diskperf *p = ffmem_new(struct diskperf);
	p->kq = FFKQ_NULL;
	p->tmr = FFTIMER_NULL;
	return p;
}

void dp_destroy(struct diskperf *p)
{
	ffmem_alignfree(p->buf);
	fffile_close(p->fd);
	fftimer_close(p->tmr, p->kq);
	ffkq_close(p->kq);
	ffvec_free(&p->qcb);
}

static void on_timer(void *param)
{
	struct task *t = param;
	struct diskperf *p = t->param;
	fftimer_consume(p->tmr);
	dp_status(p);
}

static void on_timer_stop(void *param)
{
	struct task *t = param;
	struct diskperf *p = t->param;
	fftimer_consume(p->tmr2);
	p->fin = 1;
}

static void task_prepare(struct iotask *t)
{
	// fflog("read @%U", g->rd_blocks * g->conf.block_size);
	t->off = (g->rd_blocks + g->queue_pending) * g->conf.block_size;
	ffaio_read_prepare(&t->acb, g->efd, t, g->fd, g->buf, g->conf.block_size, t->off);
	t->tstart = g->now;
}

static void task_on_read(void *param, int result)
{
	struct iotask *t = param;

	fftime tstop = g->now;
	fftime_sub(&tstop, &t->tstart);
	uint tm_usec = fftime_to_usec(&tstop);

	// fflog("read @%U: %d [%uusec]", t->off, result, tm_usec);

	g->session.max_usec = ffmax(tm_usec, g->session.max_usec);
	g->session.avg_usec += tm_usec;
	g->session.min_usec = ffmin(tm_usec, g->session.min_usec);

	g->session.nblocks++;
	g->rd_blocks++;

	if (result != g->conf.block_size) {
		if (result < 0) {
			fflog("ERROR read @%U: %E", t->off, fferr_last());
		}
		g->exit_code = 1;
		g->fin = 1;
		return;
	}

	task_prepare(t);
	*ffvec_pushT(&g->qcb, struct iocb*) = &t->acb;
	tasks_begin(g);
}

static void tasks_begin(struct diskperf *p)
{
	// fflog("read @%U", p->rd_blocks * p->conf.block_size);

	p->now = fftime_monotonic();

	int r = ffaio_submit(p->aio, p->qcb.ptr, p->qcb.len);
	FATAL(r != p->qcb.len);

	p->queue_pending += p->qcb.len;
	p->qcb.len = 0;

	fftime tsubmit = fftime_monotonic();
	fftime_sub(&tsubmit, &p->now);
	p->session.avg_submit_delay_usec += fftime_to_usec(&tsubmit);
	p->session.n_submit++;
}

static void efd_signal(void *param)
{
	struct task *t = param;
	struct diskperf *p = t->param;
	uint64 n;
	for (;;) {
		int r = read(p->efd, &n, 8);
		if (r < 0 && errno == EAGAIN)
			break;

		for (;;) {

			struct io_event events[64];
			struct timespec timeout = {};
			r = io_getevents(p->aio, 1, FF_COUNT(events), events, &timeout);
			if (r < 0) {
				if (errno == EINTR)
					continue;
				FATAL(1);
			} else if (r == 0) {
				break; // no more events
			}

			p->max_events = ffmax(r, p->max_events);
			p->now = fftime_monotonic();
			p->queue_pending -= r;
			p->session.min_queue = ffmin(p->session.min_queue, p->queue_pending);

			for (uint i = 0;  i != (uint)r;  i++) {
				struct iotask *t = (void*)(ffsize)events[i].data;
				int result = events[i].res;
				if (result < 0) {
					errno = -result;
					result = -1;
				}
				t->handler_io(t, result);
			}
		}
	}
}

static void dp_stat_merge(struct dp_stat *d, struct dp_stat *s)
{
	d->max_usec = ffmax(d->max_usec, s->max_usec);
	d->min_usec = ffmin(d->min_usec, s->min_usec);
	d->min_queue = ffmin(d->min_queue, s->min_queue);
	d->nblocks += s->nblocks;
	d->avg_usec += s->avg_usec;
	d->avg_submit_delay_usec += s->avg_submit_delay_usec;
}

static void dp_status(struct diskperf *p)
{
	p->now = fftime_monotonic();

	dp_stat_merge(&p->total, &p->session);

	struct dp_stat *s = (!p->fin) ? &p->session : &p->total;
	p->stats(p, s);

	ffmem_zero_obj(&p->session);
	p->session.min_usec = ~0U;
	p->session.min_queue = ~0U;
	s->tm_start = p->now;
}

int dp_prepare(struct diskperf *p)
{
	p->rd_blocks = p->conf.offset;
	p->buf = ffmem_align(p->conf.block_size, 4096);
	FATAL(FFKQ_NULL == (p->kq = ffkq_create()));
	FATAL(FFFILE_NULL == (p->fd = fffile_open(p->conf.dev_path, FFFILE_DIRECT | FFFILE_READONLY)));

	if (p->conf.display_interval_msec) {
		FATAL(FFTIMER_NULL == (p->tmr = fftimer_create(0)));
		p->ts_tmr.handler = on_timer;
		p->ts_tmr.param = p;
		FATAL(fftimer_start(p->tmr, p->kq, &p->ts_tmr, p->conf.display_interval_msec));
	}

	if (p->conf.stop_sec) {
		FATAL(FFTIMER_NULL == (p->tmr2 = fftimer_create(0)));
		p->ts_tmr2.handler = on_timer_stop;
		p->ts_tmr2.param = p;
		FATAL(fftimer_start(p->tmr2, p->kq, &p->ts_tmr2, p->conf.stop_sec * 1000));
	}

	FATAL(ffaio_init(&p->aio, 64));

	FATAL(-1 == (p->efd = eventfd(0, EFD_NONBLOCK)));
	p->ts_efd.handler = efd_signal;
	p->ts_efd.param = p;
	FATAL(ffkq_attach(p->kq, p->efd, &p->ts_efd, FFKQ_READ));
	return 0;
}

void dp_run(struct diskperf *p)
{
	p->now = fftime_monotonic();
	p->total.min_usec = ~0U;
	p->session.min_usec = ~0U;
	p->total.tm_start = p->now;
	p->session.tm_start = p->now;

	ffvec tasks = {};
	ffvec_zallocT(&tasks, p->conf.queue_len, struct iotask);
	tasks.len = tasks.cap;
	ffvec_zallocT(&p->qcb, p->conf.queue_len, void*);
	struct iotask *t;
	FFSLICE_WALK(&tasks, t) {
		t->handler_io = task_on_read;
		task_prepare(t);
		*ffvec_pushT(&p->qcb, struct iocb*) = &t->acb;
	}
	tasks_begin(p);

	ffkq_time tm;
	ffkq_time_set(&tm, -1);
	while (!FFINT_READONCE(p->fin)) {
		ffkq_event ev;
		int r = ffkq_wait(p->kq, &ev, 1, tm);
		if (r < 0 && fferr_last() == EINTR)
			break;
		FATAL(r < 0);

		struct task *t = ffkq_event_data(&ev);
		t->handler(t);
	}

	dp_status(p);
	ffvec_free(&tasks);
}
