#include <gtest/gtest.h>
#include <cpr/cpr.h> // Modern C++ HTTP library
#include <../json.hpp>

using json = nlohmann::json;
using namespace std;
using namespace std::chrono;

#include <cstdlib>

const std::string BASE_URL = []() {
    const char* env_port = std::getenv("NDSCPP_TEST_PORT");
    std::string port = env_port ? env_port : "7777";
    return "http://localhost:" + port + "/api";
}();

const int stddelay = 5;

const auto jsonHeader = cpr::Header{{"Content-Type", "application/json"}};
const auto noPersistParam = cpr::Parameters{{"nopersist", "1"}};


class APITest : public ::testing::Test
{
protected:

    void SetUp() override
    {
        // Clean up any existing test data
        cleanupTestData();
    }

    void TearDown() override
    {
        // Clean up after tests
        cleanupTestData();
    }

    void cleanupTestData()
    {
    }
};

// Test Controller endpoint
TEST_F(APITest, GetController)
{
    auto response = cpr::Get(cpr::Url{BASE_URL + "/controller"}, noPersistParam);
    ASSERT_EQ(response.status_code, 200);

    auto data = json::parse(response.text);
    ASSERT_TRUE(data.contains("controller"));
}
// Test Sockets endpoints
TEST_F(APITest, GetSockets)
{
    auto response = cpr::Get(cpr::Url{BASE_URL + "/sockets"}, noPersistParam);
    ASSERT_EQ(response.status_code, 200);

    auto jsonResponse = json::parse(response.text);
    ASSERT_TRUE(jsonResponse.contains("sockets")); // Ensure "sockets" key exists
    ASSERT_TRUE(jsonResponse["sockets"].is_array()); // Verify "sockets" is an array
}


TEST_F(APITest, GetSpecificSocket)
{
    // First get all sockets
    auto response = cpr::Get(cpr::Url{BASE_URL + "/sockets"}, noPersistParam);
    ASSERT_EQ(response.status_code, 200);

    // Parse the response as a JSON object
    auto jsonResponse = json::parse(response.text);

    // Ensure the "sockets" key exists and is an array
    ASSERT_TRUE(jsonResponse.contains("sockets"));
    ASSERT_TRUE(jsonResponse["sockets"].is_array());

    // Access the sockets array
    auto sockets = jsonResponse["sockets"];

    // Check if the array is not empty
    if (!sockets.empty())
    {
        // Get the first socket's ID
        int firstSocketId = sockets[0]["id"].get<int>();

        // Fetch data for the specific socket
        auto socketResponse = cpr::Get(cpr::Url{BASE_URL + "/sockets/" + std::to_string(firstSocketId)},
                                       noPersistParam);
        ASSERT_EQ(socketResponse.status_code, 200);

        // Parse the response for the specific socket
        auto socketData = json::parse(socketResponse.text);

        // Ensure the "socket" key exists in the specific socket response
        ASSERT_TRUE(socketData.contains("socket"));

        // Access the "socket" data
        auto specificSocket = socketData["socket"];

        // Validate that the ID matches
        ASSERT_EQ(specificSocket["id"].get<int>(), firstSocketId);
    }
    else
    {
        FAIL() << "The sockets array is empty.";
    }
}



// Test Canvas CRUD operations

TEST_F(APITest, CanvasCRUD)
{
    std::string canvasName = "Test Canvas " + std::to_string(std::time(nullptr));
    // Create canvas
    json canvasData = {
        {"id", -1}, // Allow the server to assign the ID
        {"name", canvasName},
        {"width", 100},
        {"height", 100}};

    auto createResponse = cpr::Post(
        cpr::Url{BASE_URL + "/canvases"},
        cpr::Body{canvasData.dump()},
        jsonHeader, noPersistParam);
    ASSERT_EQ(createResponse.status_code, 201);

    // Parse the response to get the new ID
    auto createJson = json::parse(createResponse.text);
    ASSERT_TRUE(createJson.contains("id")); // Ensure the response contains "id"
    int newId = createJson["id"].get<int>();
    ASSERT_GT(newId, 0); // Verify the ID is valid

    // Read all canvases
    auto listResponse = cpr::Get(cpr::Url{BASE_URL + "/canvases"}, noPersistParam);
    ASSERT_EQ(listResponse.status_code, 200);
    auto canvases = json::parse(listResponse.text);
    ASSERT_FALSE(canvases.empty());

    // Read specific canvas using the new ID
    auto getResponse = cpr::Get(cpr::Url{BASE_URL + "/canvases/" + std::to_string(newId)},
                                noPersistParam);
    ASSERT_EQ(getResponse.status_code, 200);
    auto canvas = json::parse(getResponse.text);
    ASSERT_EQ(canvas["name"], canvasName);

    // Delete the canvas using the new ID
    auto deleteResponse = cpr::Delete(cpr::Url{BASE_URL + "/canvases/" + std::to_string(newId)},
                                      noPersistParam);
    ASSERT_EQ(deleteResponse.status_code, 200);

    // Verify deletion
    auto verifyResponse = cpr::Get(cpr::Url{BASE_URL + "/canvases/" + std::to_string(newId)},
                                   noPersistParam);
    ASSERT_EQ(verifyResponse.status_code, 400);
}

// Test Feature operations within a canvas

TEST_F(APITest, CanvasFeatureOperations)
{
    // First create a canvas
    json canvasData = {
        {"id", -1}, // Let the server assign the ID
        {"name", "Test Canvas " + std::to_string(std::time(nullptr))},
        {"width", 100},
        {"height", 100}};

    // Send the POST request and capture the response
    auto createCanvasResponse = cpr::Post(cpr::Url{BASE_URL + "/canvases"},
                                          cpr::Body{canvasData.dump()},
                                          jsonHeader, noPersistParam);

    // Assert the response status
    ASSERT_EQ(createCanvasResponse.status_code, 201); // Ensure the canvas was created successfully

    // Parse the response body to extract the new ID
    auto responseJson = json::parse(createCanvasResponse.text);
    int newCanvasId = responseJson["id"].get<int>();

    // Use the new ID in subsequent operations
    ASSERT_GT(newCanvasId, 0); // Validate the ID is a positive number

    // Create feature with all required fields
    json featureData = {
        {"hostName", "example-host"},
        {"friendlyName", "Test Feature"},
        {"port", 1234},
        {"width", 32},
        {"height", 16},
        {"offsetX", 50},
        {"offsetY", 50},
        {"reversed", false},
        {"channel", 1},
        {"redGreenSwap", false},
        {"clientBufferCount", 8}};

    auto createFeatureResponse = cpr::Post(
        cpr::Url{BASE_URL + "/canvases/" + std::to_string(newCanvasId) + "/features"},
        cpr::Body{featureData.dump()},
        jsonHeader, noPersistParam
    );

    ASSERT_EQ(createFeatureResponse.status_code, 200);

    auto featureInfo = json::parse(createFeatureResponse.text);
    int featureId = featureInfo["id"].get<int>();

    auto getCanvasResponse = cpr::Get(cpr::Url{BASE_URL + "/canvases/" + std::to_string(newCanvasId)}, noPersistParam);

    ASSERT_EQ(getCanvasResponse.status_code, 200);
    auto canvasJson = json::parse(getCanvasResponse.text);
    ASSERT_TRUE(canvasJson.contains("features"));
    ASSERT_FALSE(canvasJson["features"].empty());

    auto features = canvasJson["features"];
    bool featureFound = false;

    for (const auto &feature : features)
    {
        if (feature["id"].get<int>() == featureId)
        {
            featureFound = true;
            ASSERT_TRUE(feature.contains("isConnected"));
            ASSERT_EQ(feature["friendlyName"], "Test Feature");
            ASSERT_EQ(feature["width"], 32);
            ASSERT_EQ(feature["height"], 16);
        }
    }

    ASSERT_TRUE(featureFound); // Ensure the feature was added to the canvas

    // Delete feature
    auto deleteFeatureResponse = cpr::Delete(
        cpr::Url{BASE_URL + "/canvases/" + std::to_string(newCanvasId) + "/features/" + std::to_string(featureId)},
        noPersistParam);
    ASSERT_EQ(deleteFeatureResponse.status_code, 200);

    // Delete the canvas
    auto deleteCanvasResponse = cpr::Delete(cpr::Url{BASE_URL + "/canvases/" + std::to_string(newCanvasId)},
                                            noPersistParam);
}

/* Causes a lot of logging of errors in the server
// Test error cases
TEST_F(APITest, ErrorHandling)
{
    // Test invalid canvas ID
    auto invalidCanvasResponse = cpr::Get(cpr::Url{BASE_URL + "/canvases/999"}, noPersistParam);
    ASSERT_EQ(invalidCanvasResponse.status_code, 404);

    // Test invalid JSON in canvas creation
    auto invalidJsonResponse = cpr::Post(cpr::Url{BASE_URL + "/canvases"},
                                         cpr::Body{"invalid json"},
                                         jsonHeader, noPersistParam);
    ASSERT_EQ(invalidJsonResponse.status_code, 400);
}
*/

// Test multiple canvas operations
TEST_F(APITest, MultipleCanvasOperations)
{
    const int NUM_CANVASES = 10;
    std::vector<int> canvasIds;

    // Create multiple canvases simultaneously
    std::vector<std::future<cpr::Response>> createFutures;
    for (int i = 0; i < NUM_CANVASES; i++)
    {
        std::this_thread::sleep_for(milliseconds(stddelay)); // Small delay

        createFutures.push_back(std::async(std::launch::async, [i]()
        {
            json canvasData = {
                {"id", -1},
                {"name", "Test Canvas " + std::to_string(i) + std::to_string(std::time(nullptr))},
                {"width", 100},
                {"height", 100}
            };

            return cpr::Post(cpr::Url{BASE_URL + "/canvases"},
                             cpr::Body{canvasData.dump()},
                             jsonHeader, noPersistParam);
        }));
    }

    // Collect canvas IDs and verify creation
    for (auto &future : createFutures)
    {
        auto response = future.get();
        ASSERT_EQ(response.status_code, 201);
        auto json_response = json::parse(response.text);
        canvasIds.push_back(json_response["id"].get<int>());
    }

    // Verify all canvases exist
    auto listResponse = cpr::Get(cpr::Url{BASE_URL + "/canvases"},
                                 noPersistParam);
    ASSERT_EQ(listResponse.status_code, 200);
    auto canvases = json::parse(listResponse.text);
    ASSERT_GE(canvases.size(), (size_t) NUM_CANVASES);

    // Cleanup all canvases concurrently
    std::vector<std::future<cpr::Response>> deleteFutures;
    for (int id : canvasIds)
    {
        deleteFutures.push_back(std::async(std::launch::async, [id]()
        {
            return cpr::Delete(cpr::Url{BASE_URL + "/canvases/" + std::to_string(id)},
                                noPersistParam);
        }));
    }

    // Verify all deletions
    for (auto &future : deleteFutures)
    {
        auto response = future.get();
        ASSERT_EQ(response.status_code, 200);
    }
}


// Test multiple feature operations within a single canvas
TEST_F(APITest, MultipleFeatureOperations)
{
    // Create a test canvas
    json canvasData = {
        {"id", -1},
        {"name", "Feature Stress Test Canvas " + std::to_string(std::time(nullptr))},
        {"width", 1000},
        {"height", 1000}};

    auto createCanvasResponse = cpr::Post(cpr::Url{BASE_URL + "/canvases"},
                                          cpr::Body{canvasData.dump()},
                                          jsonHeader, noPersistParam);

    ASSERT_EQ(createCanvasResponse.status_code, 201);
    auto canvasJson = json::parse(createCanvasResponse.text);
    int canvasId = canvasJson["id"].get<int>();

    const int NUM_FEATURES = 10;
    std::vector<int> featureIds;

    // Add multiple features concurrently
    std::vector<std::future<cpr::Response>> featureFutures;
    for (int i = 0; i < NUM_FEATURES; i++)
    {
        std::this_thread::sleep_for(milliseconds(stddelay)); // Small delay

        featureFutures.push_back(std::async(std::launch::async, [i, canvasId]()
        {
            json featureData = {
                {"hostName", "stress-host-" + std::to_string(i)},
                {"friendlyName", "Stress Feature " + std::to_string(i)},
                {"port", 1234 + i},
                {"width", 32},
                {"height", 16},
                {"offsetX", (i * 50) % 1000},
                {"offsetY", (i * 30) % 1000},
                {"reversed", false},
                {"channel", i % 4 + 1},
                {"redGreenSwap", false},
                {"clientBufferCount", 8}
            };

            return cpr::Post(cpr::Url{BASE_URL + "/canvases/" + std::to_string(canvasId) + "/features"},
                             cpr::Body{featureData.dump()},
                             jsonHeader, noPersistParam);
        }));
    }

    // Collect and verify feature creation
    for (auto &future : featureFutures)
    {
        auto response = future.get();
        ASSERT_EQ(response.status_code, 200);
        auto featureJson = json::parse(response.text);
        featureIds.push_back(featureJson["id"].get<int>());
    }

    // Delete features concurrently
    std::vector<std::future<cpr::Response>> deleteFutures;
    for (int featureId : featureIds)
    {
        deleteFutures.push_back(std::async(std::launch::async, [canvasId, featureId]()
                                           { return cpr::Delete(
                                                 cpr::Url{BASE_URL + "/canvases/" + std::to_string(canvasId) +
                                                          "/features/" + std::to_string(featureId)},
                                                 noPersistParam); }));
    }

    // Verify feature deletions
    for (auto &future : deleteFutures)
    {
        auto response = future.get();
        ASSERT_EQ(response.status_code, 200);
    }

    // Cleanup canvas
    auto deleteCanvasResponse = cpr::Delete(cpr::Url{BASE_URL + "/canvases/" + std::to_string(canvasId)},
                                            noPersistParam);
    ASSERT_EQ(deleteCanvasResponse.status_code, 200);
}

// Test rapid creation/deletion cycles
TEST_F(APITest, RapidCreationDeletion)
{
    const int NUM_CYCLES = 10;
    const int NUM_CANVASES_PER_CYCLE = 10;

    for (int cycle = 0; cycle < NUM_CYCLES; cycle++)
    {
        std::vector<int> cycleCanvasIds;

        // Create canvases
        for (int i = 0; i < NUM_CANVASES_PER_CYCLE; i++)
        {
            std::this_thread::sleep_for(milliseconds(stddelay)); // Small delay

            json canvasData = {
                {"id", -1},
                { "name", "Cycle " + std::to_string(cycle) + " Canvas " + std::to_string(i) + " " + std::to_string(std::time(nullptr)) },
                {"width", 100},
                {"height", 100}};

            auto response = cpr::Post(cpr::Url{BASE_URL + "/canvases"},
                                      cpr::Body{canvasData.dump()},
                                      jsonHeader, noPersistParam);

            ASSERT_EQ(response.status_code, 201);
            auto jsonResponse = json::parse(response.text);
            cycleCanvasIds.push_back(jsonResponse["id"].get<int>());

            // Add a feature to each canvas
            json featureData = {
                {"hostName", "cycle-host"},
                {"friendlyName", "Cycle Feature"},
                {"port", 1234},
                {"width", 32},
                {"height", 16},
                {"offsetX", 50},
                {"offsetY", 50},
                {"reversed", false},
                {"channel", 1},
                {"redGreenSwap", false},
                {"clientBufferCount", 8}};

            auto featureResponse = cpr::Post(
                cpr::Url{BASE_URL + "/canvases/" + std::to_string(cycleCanvasIds.back()) + "/features"},
                cpr::Body{featureData.dump()},
                jsonHeader, noPersistParam);
            ASSERT_EQ(featureResponse.status_code, 200);
        }

        // Delete all canvases in this cycle
        for (int id : cycleCanvasIds)
        {
            std::this_thread::sleep_for(milliseconds(stddelay)); // Small delay

            auto response = cpr::Delete(cpr::Url{BASE_URL + "/canvases/" + std::to_string(id)},
                                        noPersistParam);
            ASSERT_EQ(response.status_code, 200);
        }
    }
}

TEST_F(APITest, CanvasFeatureEffectWithSchedule)
{
    // Create a canvas
    json canvasData = {
        {"id", -1},
        {"name", "Test Canvas " + std::to_string(std::time(nullptr))},
        {"width", 100},
        {"height", 100}
    };

    auto createCanvasResponse = cpr::Post(
        cpr::Url{BASE_URL + "/canvases"},
        cpr::Body{canvasData.dump()},
        jsonHeader, noPersistParam
    );
    ASSERT_EQ(createCanvasResponse.status_code, 201);
    auto canvasJson = json::parse(createCanvasResponse.text);
    int canvasId = canvasJson["id"].get<int>();

    // Create a feature
    json featureData = {
        {"hostName", "test-host"},
        {"friendlyName", "Test Feature"},
        {"port", 1234},
        {"width", 32},
        {"height", 16},
        {"offsetX", 10},
        {"offsetY", 10},
        {"reversed", false},
        {"channel", 1},
        {"redGreenSwap", false},
        {"clientBufferCount", 8}
    };

    auto createFeatureResponse = cpr::Post(
        cpr::Url{BASE_URL + "/canvases/" + std::to_string(canvasId) + "/features"},
        cpr::Body{featureData.dump()},
        jsonHeader, noPersistParam
    );
    ASSERT_EQ(createFeatureResponse.status_code, 200);
    auto featureJson = json::parse(createFeatureResponse.text);
    int featureId = featureJson["id"].get<int>();

    // Create first effect with schedule
    json effect1Data = {
        {"type", "SolidColorFill"},
        {"name", "Test Effect 1"},
        {"color", {
            {"red", 255},
            {"green", 0},
            {"blue", 0}
        }},
        {"schedule", {
            {"daysOfWeek", 0x3E},  // Monday through Friday
            {"startTime", "09:00:00"},
            {"stopTime", "17:00:00"}
        }}
    };

    auto createEffect1Response = cpr::Post(
        cpr::Url{BASE_URL + "/canvases/" + std::to_string(canvasId) + "/effects"},
        cpr::Body{effect1Data.dump()},
        jsonHeader, noPersistParam
    );
    ASSERT_EQ(createEffect1Response.status_code, 200);

    // Create second effect
    json effect2Data = {
        {"type", "SolidColorFill"},
        {"name", "Test Effect 2"},
        {"color", {
            {"red", 0},
            {"green", 0},
            {"blue", 255}
        }}
    };

    auto createEffect2Response = cpr::Post(
        cpr::Url{BASE_URL + "/canvases/" + std::to_string(canvasId) + "/effects"},
        cpr::Body{effect2Data.dump()},
        jsonHeader, noPersistParam
    );
    ASSERT_EQ(createEffect2Response.status_code, 200);

    // Get the canvas to verify effects
    auto getCanvasResponse = cpr::Get(
        cpr::Url{BASE_URL + "/canvases/" + std::to_string(canvasId)},
        noPersistParam
    );
    ASSERT_EQ(getCanvasResponse.status_code, 200);
    auto canvasWithEffects = json::parse(getCanvasResponse.text);

    // Verify effects through effectsManager
    ASSERT_TRUE(canvasWithEffects.contains("effectsManager"));
    const auto& effectsManager = canvasWithEffects["effectsManager"];
    ASSERT_TRUE(effectsManager.contains("fps"));
    ASSERT_EQ(effectsManager["fps"].get<int>(), 30); // Default FPS
    ASSERT_TRUE(effectsManager.contains("effects"));
    const auto& effects = effectsManager["effects"];
    ASSERT_EQ(effects.size(), (size_t) 2);

    // Verify basic structure and schedule
    for (const auto& effect : effects) {
        ASSERT_TRUE(effect.contains("type"));
        ASSERT_TRUE(effect.contains("name"));
        ASSERT_TRUE(effect.contains("color"));
        ASSERT_TRUE(effect["color"].contains("r"));
        ASSERT_TRUE(effect["color"].contains("g"));
        ASSERT_TRUE(effect["color"].contains("b"));

        // If this is the first effect (with schedule)
        if (effect["name"] == "Test Effect 1") {
            ASSERT_TRUE(effect.contains("schedule"));
            ASSERT_TRUE(effect["schedule"].contains("daysOfWeek"));
            ASSERT_EQ(effect["schedule"]["daysOfWeek"], 0x3E);
            ASSERT_TRUE(effect["schedule"].contains("startTime"));
            ASSERT_EQ(effect["schedule"]["startTime"], "09:00:00");
            ASSERT_TRUE(effect["schedule"].contains("stopTime"));
            ASSERT_EQ(effect["schedule"]["stopTime"], "17:00:00");
        }
        else {
            ASSERT_FALSE(effect.contains("schedule"));
        }
    }

    // Clean up
    auto deleteFeatureResponse = cpr::Delete(
        cpr::Url{BASE_URL + "/canvases/" + std::to_string(canvasId) + "/features/" + std::to_string(featureId)},
        noPersistParam
    );
    ASSERT_EQ(deleteFeatureResponse.status_code, 200);

    auto deleteCanvasResponse = cpr::Delete(
        cpr::Url{BASE_URL + "/canvases/" + std::to_string(canvasId)},
        noPersistParam
    );
    ASSERT_EQ(deleteCanvasResponse.status_code, 200);
}

#include "../schedule.h"
#include "../solarmath.h"
#include "../basegraphics.h"
#include "../effects/auroraeffect.h"
#include "../effects/twinkleeffect.h"

shared_ptr<spdlog::logger> logger = nullptr;

class SolarTest : public ::testing::Test {
protected:
    void SetUp() override {
        globalLocation = Location{36.1612, -86.7785}; // Nashville
    }
    void TearDown() override {
        globalLocation = std::nullopt;
    }
};

TEST_F(SolarTest, TestSolarMathUTC) {
    // Nashville, TN correctly tested on exact UTC timestamps representing local April 21
    double sr = SolarMath::CalculateSolarEventUTC(2026, 4, 21, 36.1612, -86.7785, true);
    double ss = SolarMath::CalculateSolarEventUTC(2026, 4, 21, 36.1612, -86.7785, false);

    ASSERT_NEAR(sr, 11.1066, 0.01);
    ASSERT_NEAR(ss, 0.4315, 0.01);
}

TEST_F(SolarTest, TestScheduleSunriseSunset) {
    // Setup specific test date/time
    std::tm time_tmpl{};
    time_tmpl.tm_year = 2026 - 1900;
    time_tmpl.tm_mon = 4 - 1;
    time_tmpl.tm_mday = 21;

    time_tmpl.tm_hour = 12; // Noon
    time_t raw_time = std::mktime(&time_tmpl);
    auto testTime = std::chrono::system_clock::from_time_t(raw_time);

    // Prime the global cache to known strings for deterministic testing
    globalSolarEvents.dayOfYear = time_tmpl.tm_yday;
    globalSolarEvents.sunrise = "06:00:00";
    globalSolarEvents.sunset = "18:00:00";
    
    Schedule s;
    s.SetStartTime("SUNRISE");
    s.SetStopTime("SUNSET+30"); // Stop is 18:30:00

    // At Noon (12:00:00), schedule should be Active
    ASSERT_TRUE(s.IsActive(testTime));

    // At 5 AM, too early
    time_tmpl.tm_hour = 5;
    raw_time = std::mktime(&time_tmpl);
    ASSERT_FALSE(s.IsActive(std::chrono::system_clock::from_time_t(raw_time)));

    // At 19:00 (7 PM), too late (past 18:30)
    time_tmpl.tm_hour = 19;
    raw_time = std::mktime(&time_tmpl);
    ASSERT_FALSE(s.IsActive(std::chrono::system_clock::from_time_t(raw_time)));
}

static std::chrono::system_clock::time_point MakeLocalTime(int year, int month, int day, int hour = 12, int min = 0, int sec = 0) {
    std::tm t{};
    t.tm_year = year - 1900;
    t.tm_mon = month - 1;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_min = min;
    t.tm_sec = sec;
    t.tm_isdst = -1;
    return std::chrono::system_clock::from_time_t(std::mktime(&t));
}

TEST(ScheduleTest, RecurringAnnualSameYear) {
    Schedule s;
    s.SetStartDate("11-25");
    s.SetStopDate("12-26");

    EXPECT_FALSE(s.IsActive(MakeLocalTime(2026, 11, 24)));
    EXPECT_TRUE(s.IsActive(MakeLocalTime(2026, 11, 25)));
    EXPECT_TRUE(s.IsActive(MakeLocalTime(2026, 12, 2)));
    EXPECT_TRUE(s.IsActive(MakeLocalTime(2026, 12, 26)));
    EXPECT_FALSE(s.IsActive(MakeLocalTime(2026, 12, 27)));
    EXPECT_FALSE(s.IsActive(MakeLocalTime(2027, 1, 1)));
    // Repeats automatically the next year
    EXPECT_TRUE(s.IsActive(MakeLocalTime(2027, 12, 15)));
    EXPECT_TRUE(s.IsActive(MakeLocalTime(2030, 11, 25)));
}

TEST(ScheduleTest, RecurringAnnualYearWrap) {
    Schedule s;
    s.SetStartDate("12-27");
    s.SetStopDate("01-03");
    s.SetStartTime("20:00:00");
    s.SetStopTime("01:30:00");

    // Date boundaries
    EXPECT_FALSE(s.IsActive(MakeLocalTime(2026, 12, 26, 21, 0, 0)));
    EXPECT_TRUE(s.IsActive(MakeLocalTime(2026, 12, 27, 21, 0, 0)));
    EXPECT_TRUE(s.IsActive(MakeLocalTime(2026, 12, 31, 23, 59, 59)));
    EXPECT_TRUE(s.IsActive(MakeLocalTime(2027, 1, 1, 0, 0, 0)));
    EXPECT_TRUE(s.IsActive(MakeLocalTime(2027, 1, 1, 1, 29, 59)));
    EXPECT_FALSE(s.IsActive(MakeLocalTime(2027, 1, 1, 12, 0, 0)));
    EXPECT_TRUE(s.IsActive(MakeLocalTime(2027, 1, 3, 22, 0, 0)));
    EXPECT_FALSE(s.IsActive(MakeLocalTime(2027, 1, 4, 22, 0, 0)));
    EXPECT_FALSE(s.IsActive(MakeLocalTime(2027, 7, 4, 22, 0, 0)));
}

TEST(ScheduleTest, RecurringSingleDayAndUnpadded) {
    Schedule xmas;
    xmas.SetStartDate("12-25");
    xmas.SetStopDate("12-25");
    EXPECT_FALSE(xmas.IsActive(MakeLocalTime(2026, 12, 24)));
    EXPECT_TRUE(xmas.IsActive(MakeLocalTime(2026, 12, 25)));
    EXPECT_FALSE(xmas.IsActive(MakeLocalTime(2026, 12, 26)));

    Schedule unpadded;
    unpadded.SetStartDate("1-3");
    unpadded.SetStopDate("1-5");
    EXPECT_FALSE(unpadded.IsActive(MakeLocalTime(2027, 1, 2)));
    EXPECT_TRUE(unpadded.IsActive(MakeLocalTime(2027, 1, 3)));
    EXPECT_TRUE(unpadded.IsActive(MakeLocalTime(2027, 1, 5)));
    EXPECT_FALSE(unpadded.IsActive(MakeLocalTime(2027, 1, 6)));
}

TEST(ScheduleTest, AbsoluteDatesStillEnforceYear) {
    Schedule s;
    s.SetStartDate("2026-12-01");
    s.SetStopDate("2026-12-31");

    EXPECT_TRUE(s.IsActive(MakeLocalTime(2026, 12, 15)));
    EXPECT_FALSE(s.IsActive(MakeLocalTime(2027, 12, 15)));
}

class MockCanvas : public ICanvas {
    BaseGraphics _graphics;
public:
    MockCanvas(int w, int h) : _graphics(w, h) {}
    uint32_t Id() const override { return 0; }
    uint32_t SetId(uint32_t id) override { return id; }
    string Name() const override { return "Mock"; }
    uint32_t AddFeature(shared_ptr<ILEDFeature>) override { return 0; }
    bool RemoveFeatureById(uint16_t) override { return false; }
    vector<shared_ptr<ILEDFeature>> Features() override { return {}; }
    const vector<shared_ptr<ILEDFeature>> Features() const override { return {}; }
    ILEDGraphics& Graphics() override { return _graphics; }
    const ILEDGraphics& Graphics() const override { return _graphics; }
    IEffectsManager& Effects() override { throw runtime_error("unused"); }
    const IEffectsManager& Effects() const override { throw runtime_error("unused"); }
};

TEST(SeasonalPaletteTest, AuroraCustomPaletteAndRoundTrip) {
    json j = {
        {"name", "Holiday Hearth"},
        {"speed", 0.15},
        {"brightness", 0.5},
        {"palette", json::array({"#0C5220", "#D98E24", "#8C121B", "#C87D1E"})}
    };

    shared_ptr<AuroraEffect> effect;
    from_json(j, effect);
    ASSERT_NE(effect, nullptr);

    MockCanvas canvas(50, 1);
    effect->Start(canvas);
    effect->Update(canvas, 33333us);

    bool anyLit = false;
    for (int x = 0; x < 50; ++x) {
        CRGB p = canvas.Graphics().GetPixel(x, 0);
        if (p.r > 0 || p.g > 0 || p.b > 0) anyLit = true;
    }
    EXPECT_TRUE(anyLit);

    // Round-trip through JSON
    json out;
    to_json(out, *effect);
    ASSERT_TRUE(out.contains("palette"));
    ASSERT_EQ(out["palette"]["colors"].size(), 4u);

    shared_ptr<AuroraEffect> effect2;
    from_json(out, effect2);
    ASSERT_NE(effect2, nullptr);
    effect2->Start(canvas);
    effect2->Update(canvas, 33333us);

    // Empty palette falls back safely without crashing
    json emptyPal = {
        {"name", "Fallback Aurora"},
        {"palette", json::array()}
    };
    shared_ptr<AuroraEffect> fallback;
    from_json(emptyPal, fallback);
    fallback->Start(canvas);
    fallback->Update(canvas, 33333us);
    json fallbackOut;
    to_json(fallbackOut, *fallback);
    EXPECT_FALSE(fallbackOut.contains("palette"));
}

TEST(SeasonalPaletteTest, TwinkleCustomPaletteAndBackground) {
    json j = {
        {"name", "Champagne Shimmer"},
        {"starCount", 15},
        {"speed", 0.4},
        {"palette", json::array({"#E6BE68", "#FFF0CC"})},
        {"backgroundColor", "#060B20"}
    };

    shared_ptr<TwinkleEffect> effect;
    from_json(j, effect);
    ASSERT_NE(effect, nullptr);

    MockCanvas canvas(50, 1);
    effect->Start(canvas);
    effect->Update(canvas, 33333us);

    // Every pixel must be at least the background color (no black flickering holes)
    for (int x = 0; x < 50; ++x) {
        CRGB p = canvas.Graphics().GetPixel(x, 0);
        EXPECT_GE(p.r, 0x06);
        EXPECT_GE(p.g, 0x0B);
        EXPECT_GE(p.b, 0x20);
    }

    json out;
    to_json(out, *effect);
    ASSERT_TRUE(out.contains("palette"));
    ASSERT_EQ(out["palette"].size(), 2u);
    ASSERT_TRUE(out.contains("backgroundColor"));
}

TEST(SeasonalPaletteTest, NamedPaletteDictionaryLookupAndRoundTrip) {
    globalPalettes.clear();
    auto pal = ParsePaletteJson(json::array({"#009020", "#FF8C00", "#FF0018"}));
    ASSERT_TRUE(pal.has_value());
    globalPalettes.emplace("holiday-hearth", *pal);

    json auroraJson = {
        {"name", "Holiday Hearth"},
        {"speed", 0.2},
        {"brightness", 0.4},
        {"palette", "holiday-hearth"}
    };

    shared_ptr<AuroraEffect> aurora;
    from_json(auroraJson, aurora);
    ASSERT_NE(aurora, nullptr);

    MockCanvas canvas(40, 1);
    aurora->Start(canvas);
    aurora->Update(canvas, 33333us);

    // Round-trip preserves the symbolic palette name rather than expanding inline
    json auroraOut;
    to_json(auroraOut, *aurora);
    ASSERT_TRUE(auroraOut.contains("palette"));
    EXPECT_EQ(auroraOut["palette"], "holiday-hearth");

    // TwinkleEffect also resolves named palettes
    json twinkleJson = {
        {"name", "Holiday Twinkle"},
        {"starCount", 10},
        {"palette", "holiday-hearth"}
    };
    shared_ptr<TwinkleEffect> twinkle;
    from_json(twinkleJson, twinkle);
    ASSERT_NE(twinkle, nullptr);
    twinkle->Start(canvas);
    twinkle->Update(canvas, 33333us);

    json twinkleOut;
    to_json(twinkleOut, *twinkle);
    EXPECT_EQ(twinkleOut["palette"], "holiday-hearth");

    // Unknown palette name falls back cleanly without crashing
    json unknownJson = {
        {"name", "Fallback"},
        {"palette", "does-not-exist"}
    };
    shared_ptr<AuroraEffect> fallback;
    from_json(unknownJson, fallback);
    ASSERT_NE(fallback, nullptr);
    fallback->Start(canvas);
    fallback->Update(canvas, 33333us);
    json fallbackOut;
    to_json(fallbackOut, *fallback);
    EXPECT_FALSE(fallbackOut.contains("palette"));

    globalPalettes.clear();
}

