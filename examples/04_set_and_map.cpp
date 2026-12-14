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
 * EXAMPLE 04: mA::set, mA::map and mA::multimap - linear on purpose
 *******************************************************************************
 *
 * what it is:
 *   containers keyed by value, built on a list: a lookup is a scan from the
 *   head that compares keys with ==. on the eight to twenty entries an
 *   embedded map usually holds, a scan is faster than a tree and much
 *   smaller. the policy ORDER decides what a lookup that hits does:
 *   setorder::NONE leaves the entry where it is, HEAD moves it to the head,
 *   TAIL to the tail. a multimap keeps several values per key
 *
 * when to use it:
 *   few entries, looked up often: settings by name, a cache, a registry of
 *   handlers. a collection of thousands searched by order is not their job -
 *   every lookup is O(n) in the worst case
 *
 * what it shows:
 *   - HEAD: a lookup moves the hit to the head, so the next lookup of the same
 *     key - Contains() and then Remove(), say - finds it at the first
 *     comparison; NONE scans twice
 *   - TAIL as an LRU cache: the entries nobody touches sink to the head, and
 *     eviction is RemoveFirst(), without a search
 *   - Get() and Set() copy under the lock; operator[] adds a missing key
 *   - a multimap: Count() counts keys, CountValues() values; Remove() takes
 *     one value, RemoveAll() the key with all of them
 *
 * what to watch:
 *   - with HEAD or TAIL a lookup writes: even Get() relinks the entry it
 *     found. iterating while another task looks something up is unsound -
 *     iterate under Lock(), or keep setorder::NONE
 *   - the reference operator[] returns points into the node and is used after
 *     the lock is released; Get() and Set() copy under it
 *   - with HEAD the least recently used sits at the tail, and there is no
 *     RemoveLast(): eviction is Remove( GetLast()->key ), a full scan. TAIL
 *     keeps it O(1)
 *   - a key needs ==. keys and values are stored and serialised like the
 *     elements of a list: no pointers
 *
 * manual: user manual, Part VI, §6.6
 *
 * config: (none)
 *
 ******************************************************************************/
#include "microPlasma.hpp"
#include "example.hpp"
#include "mA_map.hpp"
#include "mA_set.hpp"
#include <string>

using namespace microPlasma;

/*
 * a key that counts how often it is compared
 */
struct tag_t
{
    uint32_t value;

    static inline uint32_t comparisons = 0;

    bool operator == ( const tag_t& other ) const
    {
        ++comparisons;
        return( value == other.value );
    }

};

mA::set<tag_t, mA::setorder::HEAD> moving;          // a hit moves to the head
mA::set<tag_t>                     staying;         // setorder::NONE: nothing moves

constexpr uint32_t LIMIT = 3;                       // the cache keeps three

mA::map<uint32_t, std::string, mA::setorder::TAIL> cache;      // a hit moves to the tail
mA::map<uint32_t, uint32_t>                        counters;
mA::multimap<uint32_t, uint32_t>                   readings;   // per sensor every reading

/*
 * the cache: the least recently used sit at the head, so the one to go is
 * always the first
 */
void remember( uint32_t key, const char *text )
{
    cache.Set( key, std::string( text ) );

    while( cache.Count() > LIMIT )
    {
        std::string victim;

        cache.RemoveFirst( victim );
    }

}

mP::task demo( []( mP::task *, void * )
{
    /*
     * ORDER: what a lookup does to the entry it finds
     */
    for( uint32_t v = 1; v <= 8; ++v )              // a new entry goes to the head: tag 1 ends at the tail
    {
        moving.Add( tag_t{ v } );
        staying.Add( tag_t{ v } );
    }

    tag_t::comparisons = 0;
    expect( moving.Contains( tag_t{ 1 } ) && ( tag_t::comparisons == 8 ),
            "Contains(): tag 1, the oldest, found after a scan over all eight" );

    tag_t::comparisons = 0;
    moving.Remove( tag_t{ 1 } );
    expect( tag_t::comparisons == 1, "HEAD: Remove() found it at the first comparison - Contains() had moved it to the head" );

    tag_t::comparisons = 0;
    staying.Contains( tag_t{ 1 } );
    staying.Remove( tag_t{ 1 } );
    expect( tag_t::comparisons == 16, "NONE: the same two calls scan the whole set twice, 16 comparisons" );

    /*
     * an LRU cache
     */
    remember( 1, "one" );
    remember( 2, "two" );
    remember( 3, "three" );

    std::string text;

    expect( cache.Get( 1u, text ) && ( text == "one" ), "Get() copies the value out under the lock - and key 1 moves to the tail" );

    remember( 4, "four" );                          // one too many: the head goes

    expect( cache.Count() == LIMIT,       "the cache keeps three" );
    expect( !cache.Contains( 2u, true ),  "key 2 was evicted, the least recently used" );
    expect( cache.Contains( 1u, true ),   "key 1 stayed: Get() had used it just before (true: this look moves nothing)" );

    uint32_t order[LIMIT] = {};
    uint32_t n            = 0;

    cache.Lock();
    {

        for( auto it = cache.GetFirst(); ( it != nullptr ) && ( n < LIMIT ); it = cache.GetNext( it ) )
        {
            order[n++] = it->key;
        }

    }
    cache.Unlock();

    expect( ( order[0] == 3 ) && ( order[1] == 1 ) && ( order[2] == 4 ),
            "from head to tail 3, 1, 4: from the least to the most recently used" );

    /*
     * Get() and Set() against operator[]
     */
    uint32_t value = 0;

    expect( !counters.Get( 5u, value ) && ( counters.Count() == 0 ), "Get() of a missing key says false and adds nothing" );
    expect( ( counters[5u] == 0 ) && ( counters.Count() == 1 ),      "operator[] of a missing key adds it, with the value 0" );

    counters.Set( 5u, 7u );
    expect( counters.Get( 5u, value ) && ( value == 7 ), "Set() writes under the lock, Get() reads under it" );

    /*
     * a multimap: one key, several values
     */
    readings.Set( 7u, 100u );                       // key 7 and its first value
    readings.Add( 7u, 101u );                       // more values under the same key
    readings.Add( 7u, 102u );
    readings.Set( 9u, 200u );

    expect( readings.Count() == 2, "Count() counts keys: two" );
    expect( ( readings.CountValues( 7u ) == 3 ) && ( readings.CountValues() == 4 ), "CountValues(): three under key 7, four in all" );

    expect( readings.Remove( 7u, value ) && ( value == 100 ),       "Remove( key, value ) takes one value, the first" );
    expect( readings.Get( 7u, value ) && ( value == 101 ),          "the next one stepped up" );
    expect( readings.RemoveAll( 7u ) == 2,                          "RemoveAll( key ) takes the key with all its values: two" );
    expect( !readings.Contains( 7u ) && ( readings.Count() == 1 ),  "key 7 is gone, key 9 remains" );

    finish();
}, 10, example::STACK );

int main()
{
    mP::kernel::Run();
}
