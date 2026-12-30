#include "prelude.h"

SCENARIO( "Truck driver scheduling problem", "[examples][truck_driver_scheduling_problem]" ) {
  const std::string modelFile = "examples/truck_driver_scheduling_problem/US_Truck_driver_scheduling_problem.bpmn";
  REQUIRE_NOTHROW( Model::Model(modelFile) );

  GIVEN( "Two short trips without waiting" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Driver1; TruckDriverProcess; distances := [90.0,90.0]\n"
      "Driver1; TruckDriverProcess; service_times := [30.0,30.0]\n"
      "Driver1; TruckDriverProcess; earliest_visits := [0.0,0.0]\n"
      "Driver1; TruckDriverProcess; latest_visits := [1440.0,1440.0]\n"
      "Driver1; TruckDriverProcess; default_speed := 1.0\n"
    ;

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with the guided controller" ) {
      Execution::Engine engine(model);

      auto evaluator = std::make_shared<Execution::GuidedEvaluator>();
      Execution::GreedyController controller(evaluator);
      controller.connect(&engine);
      
      Execution::MyopicMessageTaskTerminator messageTaskTerminator;
      messageTaskTerminator.connect(&engine);

      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&engine);
      dataProvider->setEndTime(1500);
      engine.run(std::move(scenario), 0);
      THEN( "Then no failure occurs" ) {
        auto failureLog = recorder.find(nlohmann::json{{"state", "FAILED"}});
        REQUIRE( failureLog.size() == 0 );
      }
      THEN( "Then the process completes at the correct time" ) {
        auto processLog = recorder.find(nlohmann::json{{"state", "DONE"}},nlohmann::json{{"nodeId", nullptr}});
        REQUIRE( processLog.size() == 1 );
        REQUIRE( processLog.back()["status"]["timestamp"] == 240 );
//std::cout<< processLog.dump() << std::endl;
      }
    }
  }
  
  GIVEN( "One longer trip with waiting" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Driver1; TruckDriverProcess; distances := [510.0]\n"
      "Driver1; TruckDriverProcess; service_times := [30.0]\n"
      "Driver1; TruckDriverProcess; earliest_visits := [900.0]\n"
      "Driver1; TruckDriverProcess; latest_visits := [1440.0]\n"
      "Driver1; TruckDriverProcess; default_speed := 1.0\n"
    ;
    // T_MAX_DRIVING_SINCE_REST: 11h
    // T_MAX_ELAPSED_SINCE_REST: 14h
    // T_MAX_ELAPSED_SINCE_BREAK: 8h
    // T_REST: 10h
    // T_BREAK: ½h
    // Solution: D8h, B½, D½, W6 ,S½ => 15½
    // Solution: D8h, B½, D½, R10 ,S½ => 19½
    // Solution: D8h, R10, D½, S½ => 19h

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with the guided controller" ) {
      Execution::Engine engine(model);

      auto evaluator = std::make_shared<Execution::GuidedEvaluator>();
      Execution::GreedyController controller(evaluator);
      controller.connect(&engine);
      
      Execution::MyopicMessageTaskTerminator messageTaskTerminator;
      messageTaskTerminator.connect(&engine);

      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&engine);
      dataProvider->setEndTime(1500);
      engine.run(std::move(scenario), 0);
      THEN( "Then no failure occurs" ) {
        auto failureLog = recorder.find(nlohmann::json{{"state", "FAILED"}});
        REQUIRE( failureLog.size() == 0 );
      }
      THEN( "Then the process completes at the correct time" ) {
        auto processLog = recorder.find(nlohmann::json{{"state", "DONE"}},nlohmann::json{{"nodeId", nullptr}});
        REQUIRE( processLog.size() == 1 );
        REQUIRE( processLog.back()["status"]["timestamp"] >= 930 ); // if break is chosen during trip
        REQUIRE( processLog.back()["status"]["timestamp"] <= 1170 ); // if rest is chosen during trip
      }
    }
  }

  GIVEN( "Multiple trips with alternative solutions" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Driver1; TruckDriverProcess; distances := [360.0,360.0]\n"  // Two 6h trips
      "Driver1; TruckDriverProcess; service_times := [30.0,30.0]\n"    // Two ½h services
      "Driver1; TruckDriverProcess; earliest_visits := [600.0,900.0]\n"
      "Driver1; TruckDriverProcess; latest_visits := [1800.0,1800.0]\n"
      "Driver1; TruckDriverProcess; default_speed := 1.0\n"
    ;
    // T_MAX_DRIVING_SINCE_REST: 11h
    // T_MAX_ELAPSED_SINCE_REST: 14h
    // T_MAX_ELAPSED_SINCE_BREAK: 8h
    // T_REST: 10h
    // T_BREAK: ½h
    // Solution: D6, B½,W3½, S½, D3, R10, D3, S½ => 27h
    // Solution: D6, W4, S½, B½, D1, R10, D3, S½ => 27½h
    // Solution: D6, R10, S½, D6, S½ => 23h

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with the guided greedy controller" ) {
      Execution::Engine engine(model);

      auto evaluator = std::make_shared<Execution::GuidedEvaluator>();
      Execution::GreedyController controller(evaluator);
      controller.connect(&engine);
      
      Execution::MyopicMessageTaskTerminator messageTaskTerminator;
      messageTaskTerminator.connect(&engine);

      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&engine);
      dataProvider->setEndTime(2000);
      engine.run(std::move(scenario), 0);
      THEN( "Then no failure occurs" ) {
        auto failureLog = recorder.find(nlohmann::json{{"state", "FAILED"}});
        REQUIRE( failureLog.size() == 0 );
      }
      THEN( "Then the process completes at the correct non-optimal time" ) {
        auto processLog = recorder.find(nlohmann::json{{"state", "DONE"}},nlohmann::json{{"nodeId", nullptr}});
        REQUIRE( processLog.size() == 1 );

        REQUIRE( (processLog.back()["status"]["timestamp"] >= 1380) ); 
        REQUIRE( (processLog.back()["status"]["timestamp"] <= 1650) ); 
      }
    }
  }

  GIVEN( "A trip driven at half the default speed" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION; DISCLOSURE; READY; COMPLETION\n"
      "Driver1; TruckDriverProcess; distances := [400.0];;;\n"
      "Driver1; TruckDriverProcess; service_times := [30.0];;;\n"
      "Driver1; TruckDriverProcess; earliest_visits := [0.0];;;\n"
      "Driver1; TruckDriverProcess; latest_visits := [1440.0];;;\n"
      "Driver1; TruckDriverProcess; default_speed := 1.0;;;\n"
      "Driver1; DriveTask;;;; avg_speed := 0.5\n"
      "Driver1; DriveTask;;;; duration := max{ 0, min{ ( remaining_distance + distance ) / avg_speed, max_driving_since_rest - driving_since_rest + distance / default_speed, max_elapsed_since_rest - (time - last_rest), max_elapsed_since_break - (time - last_break) } }\n"
      "Driver1; DriveTask;;;; remaining_distance -= ( duration * avg_speed - distance )\n"
      "Driver1; DriveTask;;;; loop := ( remaining_distance > 0 )\n"
      "Driver1; DriveTask;;;; driving_since_rest += ( duration - distance / default_speed )\n"
      "Driver1; DriveTask;;;; distance := duration * avg_speed\n"
      "Driver1; DriveTask;;;; timestamp := time + duration\n"
    ;
    // At the default speed, the trip takes 400 minutes without any break or rest.
    // At half the speed:
    // - drive 480 minutes (max_elapsed_since_break), 160 remaining, break of 30 minutes
    // - drive 180 minutes (max_driving_since_rest), 70 remaining, rest of 600 minutes
    // - drive 140 minutes, service of 30 minutes => 1460

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StochasticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with the guided controller" ) {
      Execution::Engine engine(model);

      auto evaluator = std::make_shared<Execution::GuidedEvaluator>();
      Execution::GreedyController controller(evaluator);
      controller.connect(&engine);
      
      Execution::MyopicMessageTaskTerminator messageTaskTerminator;
      messageTaskTerminator.connect(&engine);

      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&engine);
      dataProvider->setEndTime(2000);
      engine.run(std::move(scenario), 0);
      THEN( "Then no failure occurs" ) {
        auto failureLog = recorder.find(nlohmann::json{{"state", "FAILED"}});
        REQUIRE( failureLog.size() == 0 );
      }
      THEN( "Then the remaining distance is driven within the driving time limits" ) {
        auto driveLog = recorder.find(nlohmann::json{{"nodeId", "DriveTask"},{"state", "COMPLETED"}});
        REQUIRE( driveLog.size() == 3 );

        REQUIRE( driveLog[0]["status"]["timestamp"] == 480.0 );
        REQUIRE( driveLog[0]["status"]["duration"] == 480.0 );
        REQUIRE( driveLog[0]["status"]["distance"] == 240.0 );
        REQUIRE( driveLog[0]["status"]["remaining_distance"] == 160.0 );
        REQUIRE( driveLog[0]["status"]["driving_since_rest"] == 480.0 );

        REQUIRE( driveLog[1]["status"]["timestamp"] == 690.0 );
        REQUIRE( driveLog[1]["status"]["duration"] == 180.0 );
        REQUIRE( driveLog[1]["status"]["distance"] == 90.0 );
        REQUIRE( driveLog[1]["status"]["remaining_distance"] == 70.0 );
        REQUIRE( driveLog[1]["status"]["driving_since_rest"] == 660.0 );

        REQUIRE( driveLog[2]["status"]["timestamp"] == 1430.0 );
        REQUIRE( driveLog[2]["status"]["duration"] == 140.0 );
        REQUIRE( driveLog[2]["status"]["distance"] == 70.0 );
        REQUIRE( driveLog[2]["status"]["remaining_distance"] == 0.0 );
        REQUIRE( driveLog[2]["status"]["driving_since_rest"] == 140.0 );
      }
      THEN( "Then the process completes at the correct time" ) {
        auto processLog = recorder.find(nlohmann::json{{"state", "DONE"}},nlohmann::json{{"nodeId", nullptr}});
        REQUIRE( processLog.size() == 1 );
        REQUIRE( processLog.back()["status"]["timestamp"] == 1460.0 );
      }
    }
  }
}

