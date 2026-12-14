/*******************************************************************************
 * Copyright (c) 2026 Tim Wensky
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 ******************************************************************************/

/*******************
 * EXAMPLE 03: mA::dll::list - a list that tasks can wait on
 *******************************************************************************
 *
 * what it is:
 *   a doubly linked list that hands out its elements as plain T* into its
 *   nodes. every call locks the list by itself, every list allocates through
 *   its own allocator policy, and its count is a kernel object: a task can
 *   wait until the list holds something
 *
 * when to use it:
 *   for a collection that changes while it is used, from more than one task:
 *   work lists, pending requests, registries. items passed in order from one
 *   task to another, a fixed number of them, are the job of mP::queue
 *
 * what it shows:
 *   - slot-first: AddTail() links a fresh slot and returns it for filling;
 *     value-first: AddTail( job ) copies the job in, in one call
 *   - Wait() returns as soon as the list holds an entry; it takes nothing
 *   - Lock() / Unlock() keep several calls together - here the filling of a
 *     slot, which the waiting task could otherwise take half done
 *   - Find() by value or with a predicate, IndexOf(), Contains()
 *   - MoveHead() and SetHead() reorder the nodes; nothing is allocated, and a
 *     handle stays valid
 *   - mA::sta::dll::list for one task alone: the same list without the lock
 *     around every call
 *
 * what to watch:
 *   - a handle is a pointer into a node. after Remove() it is stale; the list
 *     recognises most stale handles, but that is a check over freed memory,
 *     not a guarantee
 *   - a slot from AddTail() counts from the moment it is linked, before it is
 *     filled: fill it under Lock() when another task may take it
 *   - Wait() wakes every waiting task; with two consumers, RemoveHead() of the
 *     second may still find the list empty
 *   - a sta:: list binds to an mA::dll::list& without a word: the missing lock
 *     does not show in the type
 *   - a list can serialise itself, so its elements have to be data: a list of
 *     pointers does not compile
 *
 * manual: user manual, Part VI, §6.4 and §6.6
 *
 * config: (none)
 *
 ******************************************************************************/
#include "microPlasma.hpp"
#include "example.hpp"
#include "mA_list.hpp"

using namespace microPlasma;

/*
 * a job: an id and what it costs. == compares the ids; Find(), IndexOf() and
 * Contains() with a value use it
 */
struct job_t
{
    uint32_t id;
    uint32_t cost;

    bool operator == ( const job_t& other ) const
    {
        return( id == other.id );
    }

};

mA::dll::list<job_t> jobs;                          // its nodes come from the heap of the kernel

/*
 * the costs of any list of jobs, read under its lock
 */
uint32_t total( const mA::dll::list<job_t>& list )
{
    uint32_t sum = 0;

    list.Lock();
    {

        for( job_t *p = list.GetHead(); p != nullptr; p = list.GetNext( p ) )
        {
            sum += p->cost;
        }

    }
    list.Unlock();

    return( sum );
}

mP::task producer( []( mP::task *, void * )
{
    /*
     * slot-first: the list links a fresh slot and returns it. it counts at
     * once, and the worker waits for exactly that - Lock() keeps the worker out
     * until the slot holds the job
     */
    jobs.Lock();
    {
        job_t *slot = jobs.AddTail();

        slot->id   = 1;
        slot->cost = 30;
    }
    jobs.Unlock();

    /*
     * value-first: the job is copied in, in one call
     */
    jobs.AddTail( job_t{ 2, 50 } );
    jobs.AddTail( job_t{ 3, 20 } );
    jobs.AddHead( job_t{ 4, 10 } );
}, 20, example::STACK );

mP::task worker( []( mP::task *, void * )
{
    job_t job = {};

    expect( jobs.Wait( 100 ),                      "Wait() returned as soon as the list held a job" );
    expect( jobs.RemoveHead( job ),                "RemoveHead() took it out" );
    expect( ( job.id == 1 ) && ( job.cost == 30 ), "it was filled before the worker got it: the producer held Lock()" );

    mP::task::Delay( 2 );                          // the producer adds three more and ends

    expect( jobs.Count() == 3,                     "three jobs wait" );
    expect( jobs.GetHead()->id == 4,               "AddHead() put job 4 in front of 2 and 3" );

    /*
     * searching
     */
    job_t *three = jobs.Find( job_t{ 3, 0 } );
    job_t *dear  = jobs.Find( []( job_t *j ) { return( j->cost > 40 ); } );

    expect( ( three != nullptr ) && ( three->cost == 20 ), "Find() by value: job 3, found by its id" );
    expect( jobs.IndexOf( job_t{ 3, 0 } ) == 2,            "IndexOf(): job 3 is the third" );
    expect( ( dear != nullptr ) && ( dear->id == 2 ),      "Find() with a predicate: job 2, the first that costs more than 40" );

    /*
     * reordering: the nodes move, nothing is allocated
     */
    jobs.MoveHead( three );
    expect( jobs.GetHead() == three, "MoveHead(): the node of job 3 is in front now - the same node, its handle still holds" );

    jobs.SetHead( dear );
    expect( ( jobs.GetHead() == dear ) && ( jobs.GetNext( dear ) == three ),
            "SetHead(): job 2 in front, the ring turned - job 3 still follows it" );

    expect( total( jobs ) == 80, "total() reads the whole list under its lock: 50 + 20 + 10" );

    jobs.Remove( three );                          // from here on the handle three is stale
    expect( !jobs.Contains( job_t{ 3, 0 } ) && ( jobs.Count() == 2 ), "Remove() by handle: job 3 is gone" );

    /*
     * a list of one task alone: no lock around every call
     */
    mA::sta::dll::list<job_t> mine;

    mine.AddTail( job_t{ 7, 5 } );
    mine.AddTail( job_t{ 8, 6 } );

    expect( total( mine ) == 11, "a sta:: list is an mA::dll::list: total() takes it as well" );

    finish();
}, 10, example::STACK );

int main()
{
    mP::kernel::Run();
}
