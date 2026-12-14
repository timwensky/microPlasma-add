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
 * EXAMPLE 08: wiring tasks together - dispatcher, qlink, q2link, mbxlink
 *******************************************************************************
 *
 * one sample, four ways to pass it on. a sensor publishes each sample to two
 * callbacks of its own, sends it to a logger and leaves the latest one for a
 * display; a control asks the logger a question and gets the answer.
 *
 * what it is:
 *   - mA::dispatcher<Args...>: one publisher, any number of callbacks, called
 *     at once on the publisher's task and stack, in the order they
 *     subscribed. no queue, no task switch, no copy
 *   - mA::qlink<ID,T>: a handle to one mP::queue<T> that the program reaches
 *     by its type. every qlink<ID,T>, in any file, is the same queue: no
 *     global variable, no extern, no question of which one is made first
 *   - mA::q2link<ID,T>: two such queues crosswise, for exactly two endpoints:
 *     what one sends, the other receives
 *   - mA::mbxlink<ID,T> and mbx2link<ID,T>: the same on mP::mailbox, one slot
 *
 * when to use it:
 *   the dispatcher to tell several parts of one task that something happened;
 *   qlink when the parts live in different tasks and different files; q2link
 *   for a conversation between two of them; mbxlink when only the latest value
 *   counts
 *
 * what it shows:
 *   - a dispatcher calls its subscribers in order, in the publishing task;
 *     -= takes one of them out again
 *   - sensor and logger each hold a qlink<LINK_LOG, uint32_t> of their own,
 *     and both reach the same queue
 *   - the display looks late and finds only the latest sample: Overwrite()
 *     replaced the one before
 *   - q2link: the control's question lands with the logger, the logger's
 *     answer with the control
 *   - the parts are classes with their tasks made in the constructor (see the
 *     examples of the kernel, "Two ways to write a task")
 *
 * what to watch:
 *   - <ID, T> is a name for the whole program, without a namespace: keep every
 *     ID in one enum. ID alone names nothing - qlink<1, int> and
 *     qlink<1, float> are two queues
 *   - with a single qlink, a task that sends can receive its own message: for
 *     two endpoints take q2link, and never more than two instances of it
 *   - a link counts its instances (a pair link holds one of its two ends), and
 *     the last one takes the queue with it: a link cannot be copied
 *   - mbxlink: Send() waits while the slot is full, Overwrite() replaces - the
 *     latest value wins with Overwrite() only
 *   - qlink and q2link need the size: qlink<ID,T> q; does not compile
 *   - a callback must not subscribe or unsubscribe; -= takes only a handler
 *     that += returned
 *
 * manual: user manual, Part VI, §6.10
 *
 * config: (none)
 *
 ******************************************************************************/
#include "microPlasma.hpp"
#include "example.hpp"
#include "mA_dispatcher.hpp"
#include "mA_mbxlink.hpp"
#include "mA_qlink.hpp"

using namespace microPlasma;

/*
 * every link ID of the program in one enum
 */
enum link_t: uint32_t
{
    LINK_LOG = 1,                                   // the samples, to the logger
    LINK_DISPLAY,                                   // the latest sample, to the display
    LINK_REQUEST                                    // questions to the logger, and its answers
};

enum question_t: uint32_t
{
    ASK_COUNT = 1,
    ASK_SUM
};

namespace app
{
    constexpr uint32_t SAMPLES = 5;
    constexpr uint32_t LIMIT   = 3;                 // a sample above it is an alarm
}

class CSensor
{
    public:
        static constexpr uint32_t PRIORITY = 12;

        CSensor():
            _log( app::SAMPLES ),
            _task( [this]( mP::task *, void * ) { run(); }, PRIORITY, example::STACK )
        {
        }

        uint32_t Seen() const   { return( _seen ); }
        uint32_t Alarms() const { return( _alarms ); }

    private:
        void run()
        {
            /*
             * two subscribers. they run in this task, at the moment of
             * publishing, in the order they subscribed
             */
            _onSample += [this]( uint32_t ) { ++_seen; };
            auto alarm = _onSample += [this]( uint32_t v ) { if( v > app::LIMIT ) { ++_alarms; } };

            for( uint32_t v = 1; v <= app::SAMPLES; ++v )
            {
                _onSample( v );                     // both subscribers, now
                _log.Send( v );                     // to whoever holds qlink<LINK_LOG, uint32_t>
                _display.Overwrite( v );            // the display keeps the latest only
                mP::task::Delay( 1 );
            }

            _onSample -= alarm;                     // one subscriber leaves
            _onSample( app::LIMIT + 1 );            // only the counter hears this one
        }

    private:
        mA::dispatcher<uint32_t>            _onSample;
        mA::qlink<LINK_LOG, uint32_t>       _log;
        mA::mbxlink<LINK_DISPLAY, uint32_t> _display;
        uint32_t                            _seen   = 0;
        uint32_t                            _alarms = 0;
        mP::task                            _task;  // the task member last
};

class CLogger
{
    public:
        static constexpr uint32_t PRIORITY = 10;

        CLogger():
            _log( app::SAMPLES ),
            _requests( 1 ),
            _task( [this]( mP::task *, void * ) { run(); }, PRIORITY, example::STACK )
        {
        }

    private:
        void run()
        {
            uint32_t v;

            while( _log.Receive( v, 20 ) == mT::result::OK )   // the queue the sensor sends into
            {
                ++_logged;
                _sum += v;
            }

            /*
             * the samples have stopped: answer the question that comes
             */
            uint32_t question;

            if( _requests.Receive( question, 100 ) == mT::result::OK )
            {
                _requests.Send( ( question == ASK_COUNT ) ? _logged : _sum );
            }

        }

    private:
        mA::qlink<LINK_LOG, uint32_t>      _log;
        mA::q2link<LINK_REQUEST, uint32_t> _requests;
        uint32_t                           _logged = 0;
        uint32_t                           _sum    = 0;
        mP::task                           _task;
};

class CDisplay
{
    public:
        static constexpr uint32_t PRIORITY = 14;

        CDisplay():
            _task( [this]( mP::task *, void * ) { run(); }, PRIORITY, example::STACK )
        {
        }

        uint32_t Shown() const { return( _shown ); }
        bool     More() const  { return( _more ); }

    private:
        void run()
        {
            mP::task::Delay( app::SAMPLES + 2 );    // a slow display: it looks when the sensor is done

            uint32_t later = 0;

            _display.Receive( _shown, mT::timeout::NONE );
            _more = ( _display.Receive( later, mT::timeout::NONE ) == mT::result::OK );
        }

    private:
        mA::mbxlink<LINK_DISPLAY, uint32_t> _display;
        uint32_t                            _shown = 0;
        bool                                _more  = true;
        mP::task                            _task;
};

CSensor  sensor;
CLogger  logger;
CDisplay display;

class CControl
{
    public:
        static constexpr uint32_t PRIORITY = 16;

        CControl():
            _requests( 1 ),
            _task( [this]( mP::task *, void * ) { run(); }, PRIORITY, example::STACK )
        {
        }

    private:
        void run()
        {
            mP::task::Delay( 30 );                  // the sensor is done, the logger has seen every sample

            uint32_t answer = 0;

            _requests.Send( ASK_COUNT );

            expect( _requests.Receive( answer, 20 ) == mT::result::OK, "q2link: the logger answered on the other queue of the pair" );
            expect( answer == app::SAMPLES,                             "qlink: it logged every sample the sensor sent - one queue, two handles" );
            expect( sensor.Seen() == app::SAMPLES + 1,                  "dispatcher: the counter heard every sample, and the one after the alarm left" );
            expect( sensor.Alarms() == 2,                               "the alarm heard the two samples above the limit, then it left" );
            expect( display.Shown() == app::SAMPLES,                    "mbxlink: the display found only the latest sample" );
            expect( !display.More(),                                    "one slot: nothing was behind it" );

            finish();
        }

    private:
        mA::q2link<LINK_REQUEST, uint32_t> _requests;
        mP::task                           _task;
};

CControl control;

int main()
{
    mP::kernel::Run();
}
