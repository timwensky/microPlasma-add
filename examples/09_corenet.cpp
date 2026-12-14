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
 * EXAMPLE 09: mA::corenet - a bus that routes by bits
 *******************************************************************************
 *
 * a controller sends commands to a motor, a panel and a logger - to one of
 * them, to a group, to all - with one call each time.
 *
 * what it is:
 *   a message bus whose participants are named by a type, like the links of
 *   example 08: every corenet<ID,T> of the program is on the same bus. a
 *   message carries a 64-bit id that is a routing mask: Send() puts a copy
 *   into the queue of every participant whose filter holds all bits of the
 *   id. broadcast, a group and a single receiver are the same call with a
 *   different id
 *
 * when to use it:
 *   when the sender should not know who listens: events for the whole
 *   machine, commands to groups of components. for one fixed receiver a
 *   qlink is simpler
 *
 * what it shows:
 *   - a filter of its own bit reaches one participant; a group is a bit that
 *     several filters hold; id 0 reaches every participant
 *   - an id with two bits reaches only a filter that holds both - here none
 *   - a participant joins with EnableListen() and receives with Listen(); the
 *     controller sends without listening and hears nothing
 *   - three participants are objects of one class, each with its filter
 *
 * what to watch:
 *   - the rule is "every bit of the id is in the filter", not "any bit"
 *   - only a participant that called EnableListen() receives. a sender does
 *     not get its own message unless it asks for an echo and listens itself
 *   - Send() never waits: a full queue loses the message without a word. size
 *     the queues for the bursts you expect
 *   - the bus is a static member of the template: call EnableListen() and
 *     Send() in a task, not in the constructor of another global object
 *   - a corenet can be neither copied nor moved
 *
 * manual: user manual, Part VI, §6.10
 *
 * config: (none)
 *
 ******************************************************************************/
#include "microPlasma.hpp"
#include "example.hpp"
#include "mA_corenet.hpp"

using namespace microPlasma;

enum net_t: uint32_t
{
    NET_MACHINE = 1                                 // the one bus of this program
};

/*
 * the routing bits: a message reaches every participant whose filter holds
 * all bits of its id
 */
namespace route
{
    constexpr uint64_t ALL    = 0;                  // no bit: in every filter
    constexpr uint64_t MOTOR  = 1ull << 0;
    constexpr uint64_t PANEL  = 1ull << 1;
    constexpr uint64_t LOGGER = 1ull << 2;
    constexpr uint64_t UI     = 1ull << 8;          // a group: panel and logger
}

enum code_t: uint32_t
{
    SPEED = 1,
    SHOW,
    STOP
};

struct command_t
{
    uint32_t code;
    uint32_t value;
};

class CParticipant
{
    public:
        static constexpr uint32_t PRIORITY = 10;

        CParticipant( uint64_t filter ):
            _net( filter ),
            _task( [this]( mP::task *, void * ) { run(); }, PRIORITY, example::STACK )
        {
        }

        uint32_t Received() const { return( _received ); }
        uint32_t Last() const     { return( _last ); }

    private:
        void run()
        {
            uint64_t  id;
            command_t command;

            _net.EnableListen( 4 );                 // joins the bus - here in the task, not in the constructor

            while( _net.Listen( id, command, 100 ) == mT::result::OK )
            {
                ++_received;

                if( command.code == STOP )
                {
                    break;
                }

                _last = command.value;
            }

            _net.DisableListen();
        }

    private:
        mA::corenet<NET_MACHINE, command_t> _net;
        uint32_t                            _received = 0;
        uint32_t                            _last     = 0;
        mP::task                            _task;  // the task member last
};

CParticipant motor ( route::MOTOR );
CParticipant panel ( route::PANEL  | route::UI );
CParticipant logger( route::LOGGER | route::UI );

class CController
{
    public:
        static constexpr uint32_t PRIORITY = 20;

        CController():
            _task( [this]( mP::task *, void * ) { run(); }, PRIORITY, example::STACK )
        {
        }

    private:
        void run()
        {
            mP::task::Delay( 1 );                   // by now every participant listens

            _net.Send( route::MOTOR, command_t{ SPEED, 1500 } );            // one receiver
            _net.Send( route::UI,    command_t{ SHOW, 7 } );                // a group
            _net.Send( route::MOTOR | route::PANEL, command_t{ SHOW, 9 } ); // two bits: no filter holds both
            mP::task::Delay( 2 );

            expect( ( motor.Received() == 1 ) && ( motor.Last() == 1500 ),   "the motor got its own command, and only that" );
            expect( ( panel.Received() == 1 ) && ( panel.Last() == 7 ),      "the panel got the command to its group" );
            expect( ( logger.Received() == 1 ) && ( logger.Last() == 7 ),    "so did the logger, the other member of the group" );
            expect( ( motor.Last() != 9 ) && ( panel.Last() != 9 ),          "MOTOR | PANEL reached nobody: every bit of an id must be in a filter" );

            _net.Send( route::ALL, command_t{ STOP, 0 } );                  // id 0: every participant
            mP::task::Delay( 2 );

            expect( ( motor.Received() == 2 ) && ( panel.Received() == 2 ) && ( logger.Received() == 2 ),
                    "id 0 reached all three" );

            finish();
        }

    private:
        mA::corenet<NET_MACHINE, command_t> _net;  // sends only: it does not listen, so it hears nothing
        mP::task                            _task;
};

CController controller;

int main()
{
    mP::kernel::Run();
}
