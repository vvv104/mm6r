#include "mm6r/data/street_tables.h"

#include <doctest/doctest.h>

#include <ostream>

using mm6r::data::NpcGreetings;
using mm6r::data::NpcNames;
using mm6r::data::NpcNews;
using mm6r::data::TabTable;

TEST_CASE("NpcNames: the men's and the women's names under the header, the women's to the first empty cell") {
    const auto table = TabTable::parse("Male\tFemale\r\nAaron\tAlice\r\nAbe\tAmy\r\nAbel\t\r\nAdam\tAnn\r\n",
                                       "npcnames.txt");
    REQUIRE(table.ok());
    const auto names = NpcNames::parse(table.value());
    REQUIRE(names.of(0).size() == 4);
    CHECK(names.of(0)[3] == "Adam");
    REQUIRE(names.of(1).size() == 2); // Ann after the empty cell is not one (read from the exe)
    CHECK(names.of(1)[1] == "Amy");
}

TEST_CASE("NpcGreetings: messages by number and personality, and whom begging, bribing, threatening moves") {
    const auto table = TabTable::parse("Msg#\tNotes\tPeasant BTB\tThief BT\tEvil Fanatic T\r\n"
                                       "Beg\t\t1\t0\t0\r\n"
                                       "Bribe\t\t1\t1\t0\r\n"
                                       "Threat\t\t1\t1\t1\r\n"
                                       "1\t\"Rep ok\"\tHello %01.\t\"Hi, %02.\"\tGo.\r\n",
                                       "npcBTB.txt");
    REQUIRE(table.ok());
    const auto greetings = NpcGreetings::parse(table.value());
    REQUIRE(greetings.column("Thief").has_value());
    const auto thief = *greetings.column("Thief");
    CHECK(greetings.message(1, thief) == "Hi, %02.");
    CHECK(greetings.column("Fanatic") == 2u);
    CHECK_FALSE(greetings.column("Noble").has_value());
    CHECK_FALSE(greetings.allows(NpcGreetings::Way::Beg, thief));
    CHECK(greetings.allows(NpcGreetings::Way::Bribe, thief));
    CHECK(greetings.allows(NpcGreetings::Way::Threat, 2));
    CHECK(greetings.message(9, thief).empty());
}

TEST_CASE("NpcNews: the items under the two header rows, by map") {
    const auto table = TabTable::parse("Regional News\r\n#\tMap\tTopic\tNews Text\r\n"
                                       "1\t40\tGoblinwatch\t\"Goblins, I hear.\"\r\n"
                                       "2\t1\tWeather\tRain.\r\n"
                                       "3\t40\tBaa\tA temple.\r\n",
                                       "NPCNews.txt");
    REQUIRE(table.ok());
    const auto news = NpcNews::parse(table.value());
    REQUIRE(news.items().size() == 3);
    const auto here = news.of(40);
    REQUIRE(here.size() == 2);
    CHECK(here[0]->topic == "Goblinwatch");
    CHECK(here[0]->text == "Goblins, I hear.");
    CHECK(here[1]->topic == "Baa");
}
