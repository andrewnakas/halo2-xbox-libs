"""Runs functions side by side, each in a process of its own that can be stopped when it takes too long. The process is a copy of this one, so it has all that
this one has in memory, and what it changes there goes with it. Only for Linux, as the tests are."""
import multiprocessing
import multiprocessing.connection
import os
import signal
import time
import traceback

NO_LIMIT = 3600                                        # seconds, for work that has said nothing about its time


class Broken(Exception):
    """The work itself has failed, and not what it looked at."""


class Report:
    """With this the work tells how long its next step may take."""

    def __init__(self, pipe):
        self.pipe = pipe

    def step(self, name, seconds):
        """The step that begins now has a name, and so many seconds."""
        self.pipe.send(('step', name, seconds))


def _in_the_child(function, arguments, pipe):
    os.setsid()                                        # a group of its own, with all programs that it starts
    try:
        pipe.send(('done', function(Report(pipe), *arguments)))
    except Exception:
        pipe.send(('broken', traceback.format_exc()))
    pipe.close()
    os._exit(0)                                        # what the first process has open is not for this one to close


def side_by_side(function, tasks, at_once, too_long):
    """Calls function(report, *arguments) for each of the tasks, which are tuples of arguments, at most so many at the same time. Yields (number of the task, its
    result) as they come. too_long: gives the result for a task that was stopped, from the task's number and the name of its last step."""
    context = multiprocessing.get_context('fork')
    waiting, running = list(enumerate(tasks))[::-1], {}

    def end(pipe):
        number, process, _, _ = running.pop(pipe)
        pipe.close()
        try:
            os.killpg(process.pid, signal.SIGKILL)     # the group of this child: whatever it has started and not ended
        except ProcessLookupError:
            pass
        process.join()
        return number
    try:
        while waiting or running:
            while waiting and len(running) < at_once:
                number, arguments = waiting.pop()
                ours, theirs = context.Pipe(duplex=False)
                process = context.Process(target=_in_the_child, args=(function, arguments, theirs))
                process.start()
                theirs.close()
                running[ours] = [number, process, '', time.monotonic() + NO_LIMIT]
            left = min(until for *_, until in running.values()) - time.monotonic()
            for pipe in multiprocessing.connection.wait(list(running), max(left, 0)):
                try:
                    kind, *said = pipe.recv()
                except EOFError:
                    raise Broken(f'a process has ended without a result, in {running[pipe][2]!r}') from None
                if kind == 'step':
                    running[pipe][2:] = said[0], time.monotonic() + said[1]
                elif kind == 'broken':
                    raise Broken(said[0])
                else:
                    yield end(pipe), said[0]
            for pipe in [pipe for pipe, (*_, until) in running.items() if until <= time.monotonic()]:
                step = running[pipe][2]
                number = end(pipe)
                yield number, too_long(number, step)
    finally:
        for pipe in list(running):
            end(pipe)
