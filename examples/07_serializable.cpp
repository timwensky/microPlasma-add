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
 * EXAMPLE 07: mA::serializable - the members declare themselves stored
 *******************************************************************************
 *
 * the station of example 06 once more, without serialize() and
 * deserialize(): a macro on each member says that it is stored.
 *
 * what it is:
 *   a class derives from mA::serializable and marks its members with the
 *   macros mA_SERIALIZABLE...; the two functions are written for it. the
 *   members stay ordinary members - no RAM is added, the access is as
 *   written, copying works as for any class. the bytes are those of a
 *   serialize() that writes the version and then the members in the order of
 *   their declaration, the base first: a class written by hand can switch
 *   without converting stored data
 *
 * when to use it:
 *   when a class only lists its members. then the two functions are
 *   bookkeeping, and bookkeeping is where a forgotten line hides. a member
 *   that was dropped or changed its type is the job of convertVersion(),
 *   which the class overrides
 *
 * what it shows:
 *   - the macros, a part that is itself marked, a list among the members
 *   - the bytes are those written by hand, version first
 *   - SINCE( 2 ): a record of version 1 leaves the members version 2 added
 *     at their initial values
 *   - a record of a newer version is not read at all
 *   - a derived class names its base; the base's members come first
 *
 * what to watch:
 *   - only members with a macro between mA_SERIALIZABLE_BEGIN and
 *     mA_SERIALIZABLE_END are stored. a member without the macro, or outside
 *     the markers, is not
 *   - one member macro per line: the line is its key
 *   - a type with a comma needs a using name first
 *   - SINCE( V ) needs a VERSION of at least V. a derived class has a VERSION
 *     of at least that of its base: base and derived share one count
 *   - a newer record leaves the object as it was and the rest of the record
 *     in the serialiser
 *   - a record costs two virtual calls more than one written by hand
 *
 * manual: user manual, Part VI, §6.8, "Letting the members describe
 *         themselves"
 *
 * config: (none)
 *
 ******************************************************************************/
#include "microPlasma.hpp"
#include "example.hpp"
#include "mA_list.hpp"
#include "mA_serializer.hpp"
#include <string>
#include <vector>

using namespace microPlasma;

/*
 * a part of the record, marked as well. without a version it writes only its
 * members: as a part of a record it needs none
 */
class calibration_t: public mA::serializable
{
    mA_SERIALIZABLE_BEGIN()

    public:
        mA_SERIALIZABLE( int32_t,  offset ) = 0;
        mA_SERIALIZABLE( uint32_t, gain )   = 1000;

    mA_SERIALIZABLE_END
};

/*
 * the record of a station: what firmware 1 stored, and what version 2 added
 */
class station_t: public mA::serializable
{
    mA_SERIALIZABLE_BEGIN()

    public:
        mA_SERIALIZABLE(          std::string,             name );
        mA_SERIALIZABLE(          uint32_t,                interval ) = 100;
        mA_SERIALIZABLE_SINCE( 2, calibration_t,           calibration );
        mA_SERIALIZABLE_SINCE( 2, mA::dll::list<uint32_t>, limits );

    mA_SERIALIZABLE_END
    mA_SERIALIZABLE_VERSION( 2 )
};

/*
 * a pump station is a station with more: it names its base
 */
class pump_t: public station_t
{
    mA_SERIALIZABLE_BEGIN( station_t )

    public:
        mA_SERIALIZABLE_SINCE( 2, uint32_t, maxSpeed ) = 3000;

    mA_SERIALIZABLE_END
    mA_SERIALIZABLE_VERSION( 2 )
};

mP::task demo( []( mP::task *, void * )
{
    station_t north;

    north.name               = "north";
    north.interval           = 250;
    north.calibration.offset = -12;
    north.calibration.gain   = 1020;
    north.limits.AddTail( 10u );
    north.limits.AddTail( 20u );

    /*
     * the same bytes as by hand
     */
    mA::serializer<>     byMacro;
    mA::serializer<>     byHand;
    std::vector<uint8_t> a;
    std::vector<uint8_t> b;

    byMacro << north;
    byHand  << uint32_t( 2 ) << north.name << north.interval << north.calibration.offset << north.calibration.gain << north.limits;

    byMacro.ToArray( a );
    byHand.ToArray( b );

    expect( !a.empty() && ( a == b ), "the bytes are those of a serialize() by hand: the version, then the members in order" );

    /*
     * and back
     */
    station_t back;

    byMacro << north;
    byMacro >> back;

    expect( ( back.name == "north" ) && ( back.interval == 250 ) && ( back.calibration.gain == 1020 ) && ( back.limits == north.limits ),
            "read back: every member, the marked part and the list included" );

    /*
     * a record of version 1: name and interval
     */
    station_t old;

    byMacro << uint32_t( 1 ) << std::string( "south" ) << uint32_t( 500 );
    byMacro >> old;

    expect( ( old.name == "south" ) && ( old.interval == 500 ),          "a record of version 1: name and interval are read" );
    expect( ( old.calibration.gain == 1000 ) && old.limits.IsEmpty(),   "SINCE( 2 ): what version 2 added keeps its initial value" );

    /*
     * a record of version 3, newer than the class
     */
    station_t keep;

    keep.name = "unchanged";
    byMacro << uint32_t( 3 ) << std::string( "future" ) << uint32_t( 1 );
    byMacro >> keep;

    expect( keep.name == "unchanged", "a record of a newer version is not read: the object stays as it was" );

    byMacro.Purge();                                // the rest of that record

    /*
     * a derived class: the base's members, then its own
     */
    pump_t pump;
    pump_t other;

    pump.name     = "pump 1";
    pump.maxSpeed = 2500;

    byMacro << pump;
    byMacro >> other;

    expect( ( other.name == "pump 1" ) && ( other.maxSpeed == 2500 ), "a derived class reads the base's members and its own" );

    finish();
}, 10, example::STACK );

int main()
{
    mP::kernel::Run();
}
