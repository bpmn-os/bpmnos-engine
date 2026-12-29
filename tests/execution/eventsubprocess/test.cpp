#include "prelude.h"

SCENARIO( "Caught error end event", "[execution][eventsubprocess]" ) {
  const std::string modelFile = "tests/execution/eventsubprocess/Caught_error.bpmn";
  REQUIRE_NOTHROW( Model::Model(modelFile) );
  GIVEN( "A single instance with no input values" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_1; Process_1;\n"
    ;

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with a recorder" ) {
      Execution::Engine engine(model);
      Execution::InstantEntry entryHandler;
      entryHandler.connect(&engine);
      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&engine);
      dataProvider->setEndTime(0);
      engine.run(std::move(scenario));
      THEN( "The dump of each entry of the token log is correct" ) {

        auto startEventLog = recorder.find(nlohmann::json{{"nodeId","StartEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( startEventLog[1]["state"] == "ENTERED" );
        REQUIRE( startEventLog[2]["state"] == "BUSY" );
        REQUIRE( startEventLog[3]["state"] == "COMPLETED" );
        REQUIRE( startEventLog[4]["state"] == "DEPARTED" );
        
        auto errorStartEventLog = recorder.find(nlohmann::json{{"nodeId","ErrorStartEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( errorStartEventLog[1]["state"] == "ENTERED" );
        REQUIRE( errorStartEventLog[2]["state"] == "BUSY" );
        REQUIRE( errorStartEventLog[3]["state"] == "COMPLETED" );
        REQUIRE( errorStartEventLog[4]["state"] == "DONE" );

        auto errorEndEventLog = recorder.find(nlohmann::json{{"nodeId","ErrorEndEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( errorEndEventLog[0]["state"] == "ARRIVED" );
        REQUIRE( errorEndEventLog[1]["state"] == "ENTERED" );
        REQUIRE( errorEndEventLog[2]["state"] == "FAILED" );

        auto processLog = recorder.find(nlohmann::json{}, nlohmann::json{{"nodeId",nullptr },{"event",nullptr },{"decision",nullptr }});
        REQUIRE( processLog[0]["state"] == "CREATED" );
        REQUIRE( processLog[1]["state"] == "READY" );
        REQUIRE( processLog[2]["state"] == "ENTERED" );
        REQUIRE( processLog[3]["state"] == "BUSY" );
        REQUIRE( processLog[4]["state"] == "COMPLETED" );
        REQUIRE( processLog[5]["state"] == "DONE" );

      }
    }
  }
}

SCENARIO( "Interrupting escalation", "[execution][eventsubprocess]" ) {
  const std::string modelFile = "tests/execution/eventsubprocess/Interrupting_escalation.bpmn";
  REQUIRE_NOTHROW( Model::Model(modelFile) );
  GIVEN( "A single instance with no input values" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_1; Process_1;\n"
    ;

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with a recorder" ) {
      Execution::Engine engine(model);
      Execution::InstantEntry entryHandler;
      entryHandler.connect(&engine);
      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&engine);
      engine.run(std::move(scenario));
      THEN( "The dump of each entry of the recorder log is correct" ) {
        auto startEventLog = recorder.find(nlohmann::json{{"nodeId","StartEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( startEventLog[1]["state"] == "ENTERED" );
        REQUIRE( startEventLog[2]["state"] == "BUSY" );
        REQUIRE( startEventLog[3]["state"] == "COMPLETED" );
        REQUIRE( startEventLog[4]["state"] == "DEPARTED" );
        
        auto escalationStartEventLog = recorder.find(nlohmann::json{{"nodeId","EscalationStartEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( escalationStartEventLog[1]["status"]["timestamp"] == 0.0);
        REQUIRE( escalationStartEventLog[1]["state"] == "ENTERED" );
        REQUIRE( escalationStartEventLog[2]["state"] == "BUSY" );
        REQUIRE( escalationStartEventLog[3]["status"]["timestamp"] == 1.0);
        REQUIRE( escalationStartEventLog[3]["state"] == "COMPLETED" );
        REQUIRE( escalationStartEventLog[4]["state"] == "DONE" );

        auto escalationEventLog = recorder.find(nlohmann::json{{"nodeId","EscalationEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( escalationEventLog[0]["state"] == "ARRIVED" );
        REQUIRE( escalationEventLog[1]["state"] == "ENTERED" );
        REQUIRE( escalationEventLog[2]["state"] == "WITHDRAWN" );

        auto activityLog = recorder.find(nlohmann::json{{"nodeId","Activity_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( activityLog[0]["state"] == "ARRIVED" );
        REQUIRE( activityLog[1]["state"] == "READY" );
        REQUIRE( activityLog[2]["state"] == "ENTERED" );
        REQUIRE( activityLog[3]["state"] == "BUSY" );
        REQUIRE( activityLog[4]["state"] == "COMPLETED" );
        REQUIRE( activityLog[5]["state"] == "DEPARTED" );

        auto processLog = recorder.find(nlohmann::json{}, nlohmann::json{{"nodeId",nullptr },{"event",nullptr },{"decision",nullptr }});
        REQUIRE( processLog[0]["state"] == "CREATED" );
        REQUIRE( processLog[1]["state"] == "READY" );
        REQUIRE( processLog[2]["state"] == "ENTERED" );
        REQUIRE( processLog[3]["state"] == "BUSY" );
        REQUIRE( processLog[4]["state"] == "COMPLETED" );
        REQUIRE( processLog[5]["state"] == "DONE" );
      }
    }
  }
}

SCENARIO( "Non-interrupting escalation", "[execution][eventsubprocess]" ) {
  const std::string modelFile = "tests/execution/eventsubprocess/Non-interrupting_escalation.bpmn";
  REQUIRE_NOTHROW( Model::Model(modelFile) );
  GIVEN( "A single instance with no input values" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_1; Process_1;\n"
    ;

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with a recorder" ) {
      Execution::Engine engine(model);
      Execution::InstantEntry entryHandler;
      entryHandler.connect(&engine);
      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&engine);
      engine.run(std::move(scenario));
      THEN( "The dump of each entry of the token log is correct" ) {
        auto startEventLog = recorder.find(nlohmann::json{{"nodeId","StartEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( startEventLog[1]["state"] == "ENTERED" );
        REQUIRE( startEventLog[2]["state"] == "BUSY" );
        REQUIRE( startEventLog[3]["state"] == "COMPLETED" );
        REQUIRE( startEventLog[4]["state"] == "DEPARTED" );
        
        auto escalationStartEventLog = recorder.find(nlohmann::json{{"nodeId","EscalationStartEvent_1" },{"state","ENTERED"}}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( escalationStartEventLog[0]["status"]["timestamp"] == 0.0);
        REQUIRE( escalationStartEventLog[0]["data"]["instance"] == "Instance_1^EventSubProcess_1#1");
        REQUIRE( escalationStartEventLog[1]["status"]["timestamp"] == 1.0);
        REQUIRE( escalationStartEventLog[1]["data"]["instance"] == "Instance_1^EventSubProcess_1#2");
        
        auto escalationEvent1Log = recorder.find(nlohmann::json{{"nodeId","EscalationEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( escalationEvent1Log[0]["state"] == "ARRIVED" );
        REQUIRE( escalationEvent1Log[1]["state"] == "ENTERED" );
        REQUIRE( escalationEvent1Log[2]["state"] == "DEPARTED" );

        auto escalationEvent2Log = recorder.find(nlohmann::json{{"nodeId","EscalationEvent_2" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( escalationEvent2Log[0]["state"] == "ARRIVED" );
        REQUIRE( escalationEvent2Log[1]["state"] == "ENTERED" );
        REQUIRE( escalationEvent2Log[2]["state"] == "DEPARTED" );

        auto activityLog = recorder.find(nlohmann::json{{"nodeId","Activity_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( activityLog[0]["state"] == "ARRIVED" );
        REQUIRE( activityLog[1]["state"] == "READY" );
        REQUIRE( activityLog[2]["state"] == "ENTERED" );
        REQUIRE( activityLog[3]["state"] == "BUSY" );
        REQUIRE( activityLog[4]["state"] == "COMPLETED" );
        REQUIRE( activityLog[5]["state"] == "DEPARTED" );
        
        auto processLog = recorder.find(nlohmann::json{}, nlohmann::json{{"nodeId",nullptr },{"event",nullptr },{"decision",nullptr }});
        REQUIRE( processLog[0]["state"] == "CREATED" );
        REQUIRE( processLog[1]["state"] == "READY" );
        REQUIRE( processLog[2]["state"] == "ENTERED" );
        REQUIRE( processLog[3]["state"] == "BUSY" );
        REQUIRE( processLog[4]["state"] == "COMPLETED" );
        REQUIRE( processLog[5]["state"] == "DONE" );

      }
    }
  }
}

SCENARIO( "Caught and rethrown error", "[execution][eventsubprocess]" ) {
  const std::string modelFile = "tests/execution/eventsubprocess/Caught_and_rethrown_error.bpmn";
  REQUIRE_NOTHROW( Model::Model(modelFile) );
  GIVEN( "A single instance with no input values" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_1; Process_1;\n"
    ;

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with a recorder" ) {
      Execution::Engine engine(model);
      Execution::InstantEntry entryHandler;
      entryHandler.connect(&engine);
      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&engine);
      dataProvider->setEndTime(0);
      engine.run(std::move(scenario));
      THEN( "The dump of each entry of the token log is correct" ) {
        auto startEventLog = recorder.find(nlohmann::json{{"nodeId","StartEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( startEventLog[1]["state"] == "ENTERED" );
        REQUIRE( startEventLog[2]["state"] == "BUSY" );
        REQUIRE( startEventLog[3]["state"] == "COMPLETED" );
        REQUIRE( startEventLog[4]["state"] == "DEPARTED" );
        
        auto errorStartEventLog = recorder.find(nlohmann::json{{"nodeId","ErrorStartEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( errorStartEventLog[1]["state"] == "ENTERED" );
        REQUIRE( errorStartEventLog[2]["state"] == "BUSY" );
        REQUIRE( errorStartEventLog[3]["state"] == "COMPLETED" );
        REQUIRE( errorStartEventLog[4]["state"] == "DEPARTED" );

        auto errorEndEvent1Log = recorder.find(nlohmann::json{{"nodeId","ErrorEndEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( errorEndEvent1Log[0]["state"] == "ARRIVED" );
        REQUIRE( errorEndEvent1Log[1]["state"] == "ENTERED" );
        REQUIRE( errorEndEvent1Log[2]["state"] == "FAILED" );

        auto errorEndEvent2Log = recorder.find(nlohmann::json{{"nodeId","ErrorEndEvent_2" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( errorEndEvent2Log[0]["state"] == "ARRIVED" );
        REQUIRE( errorEndEvent2Log[1]["state"] == "ENTERED" );
        REQUIRE( errorEndEvent2Log[2]["state"] == "FAILED" );

        auto processLog = recorder.find(nlohmann::json{}, nlohmann::json{{"nodeId",nullptr },{"event",nullptr },{"decision",nullptr }});
        REQUIRE( processLog[0]["state"] == "CREATED" );
        REQUIRE( processLog[1]["state"] == "READY" );
        REQUIRE( processLog[2]["state"] == "ENTERED" );
        REQUIRE( processLog[3]["state"] == "BUSY" );
        REQUIRE( processLog[4]["state"] == "FAILING" );
        REQUIRE( processLog[5]["state"] == "FAILED" );
      }
    }
  }
}

SCENARIO( "Non-interrupting escalation throwing error", "[execution][eventsubprocess]" ) {
  const std::string modelFile = "tests/execution/eventsubprocess/Non-interrupting_escalation_throwing_error.bpmn";
  REQUIRE_NOTHROW( Model::Model(modelFile) );
  GIVEN( "A single instance with no input values" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_1; Process_1;\n"
    ;

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with a recorder" ) {
      Execution::Engine engine(model);
      Execution::InstantEntry entryHandler;
      entryHandler.connect(&engine);
      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&engine);
      dataProvider->setEndTime(0);
      engine.run(std::move(scenario));
      THEN( "The dump of each entry of the token log is correct" ) {
        auto startEventLog = recorder.find(nlohmann::json{{"nodeId","StartEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( startEventLog[1]["state"] == "ENTERED" );
        REQUIRE( startEventLog[2]["state"] == "BUSY" );
        REQUIRE( startEventLog[3]["state"] == "COMPLETED" );
        REQUIRE( startEventLog[4]["state"] == "DEPARTED" );
        
        auto escalationStartEventLog = recorder.find(nlohmann::json{{"nodeId","EscalationStartEvent_1" },{"state","ENTERED"}}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( escalationStartEventLog[0]["status"]["timestamp"] == 0.0);
        REQUIRE( escalationStartEventLog[0]["data"]["instance"] == "Instance_1^EventSubProcess_1#1");
        REQUIRE( escalationStartEventLog[1]["status"]["timestamp"] == 0.0);
        REQUIRE( escalationStartEventLog[1]["data"]["instance"] == "Instance_1^EventSubProcess_1#2");

        auto errorEndEventLog = recorder.find(nlohmann::json{{"nodeId","ErrorEndEvent_2" }});
        REQUIRE( errorEndEventLog[0]["state"] == "ARRIVED" );
        REQUIRE( errorEndEventLog[1]["state"] == "ENTERED" );
        REQUIRE( errorEndEventLog[2]["state"] == "FAILED" );

        auto processLog = recorder.find(nlohmann::json{}, nlohmann::json{{"nodeId",nullptr },{"event",nullptr },{"decision",nullptr }});
        REQUIRE( processLog[0]["state"] == "CREATED" );
        REQUIRE( processLog[1]["state"] == "READY" );
        REQUIRE( processLog[2]["state"] == "ENTERED" );
        REQUIRE( processLog[3]["state"] == "BUSY" );
        REQUIRE( processLog[4]["state"] == "FAILING" );
        REQUIRE( processLog[5]["state"] == "FAILED" );
      }
    }
  }
}

SCENARIO( "Interrupting escalation throwing error", "[execution][eventsubprocess]" ) {
  const std::string modelFile = "tests/execution/eventsubprocess/Interrupting_escalation_throwing_error.bpmn";
  REQUIRE_NOTHROW( Model::Model(modelFile) );
  GIVEN( "A single instance with no input values" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_1; Process_1;\n"
    ;

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with a recorder" ) {
      Execution::Engine engine(model);
      Execution::InstantEntry entryHandler;
      entryHandler.connect(&engine);
      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&engine);
      dataProvider->setEndTime(0);
      engine.run(std::move(scenario));
      THEN( "The dump of each entry of the token log is correct" ) {
        auto startEventLog = recorder.find(nlohmann::json{{"nodeId","StartEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( startEventLog[1]["state"] == "ENTERED" );
        REQUIRE( startEventLog[2]["state"] == "BUSY" );
        REQUIRE( startEventLog[3]["state"] == "COMPLETED" );
        REQUIRE( startEventLog[4]["state"] == "DEPARTED" );
        
        auto escalationStartEventLog1 = recorder.find(nlohmann::json{{"nodeId","EscalationStartEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( escalationStartEventLog1[1]["status"]["timestamp"] == 0.0);
        REQUIRE( escalationStartEventLog1[1]["state"] == "ENTERED" );
        REQUIRE( escalationStartEventLog1[2]["state"] == "BUSY" );
        REQUIRE( escalationStartEventLog1[3]["status"]["timestamp"] == 0.0);
        REQUIRE( escalationStartEventLog1[3]["state"] == "COMPLETED" );
        REQUIRE( escalationStartEventLog1[4]["state"] == "DEPARTED" );

        auto errorEndEventLog = recorder.find(nlohmann::json{{"nodeId","ErrorEndEvent_2" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( errorEndEventLog[0]["state"] == "ARRIVED" );
        REQUIRE( errorEndEventLog[1]["state"] == "ENTERED" );
        REQUIRE( errorEndEventLog[2]["state"] == "FAILED" );

        auto escalationEndEventLog = recorder.find(nlohmann::json{{"nodeId","EscalationEndEvent_1" }}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( escalationEndEventLog[0]["state"] == "ARRIVED" );
        REQUIRE( escalationEndEventLog[1]["state"] == "ENTERED" );
        REQUIRE( escalationEndEventLog[2]["state"] == "WITHDRAWN" );

        auto processLog = recorder.find(nlohmann::json{}, nlohmann::json{{"nodeId",nullptr },{"event",nullptr },{"decision",nullptr }});
        REQUIRE( processLog[0]["state"] == "CREATED" );
        REQUIRE( processLog[1]["state"] == "READY" );
        REQUIRE( processLog[2]["state"] == "ENTERED" );
        REQUIRE( processLog[3]["state"] == "BUSY" );
        REQUIRE( processLog[4]["state"] == "FAILING" );
        REQUIRE( processLog[5]["state"] == "FAILED" );
      }
    }
  }
}

SCENARIO( "N-to-1 assignment", "[execution][eventsubprocess]" ) {
  const std::string modelFile = "tests/execution/eventsubprocess/N-to-1-assignment.bpmn";
  REQUIRE_NOTHROW( Model::Model(modelFile) );
  auto model = std::make_shared<const Model::Model>(modelFile);

  Execution::Engine engine(model);

  auto evaluator = std::make_shared<Execution::GuidedEvaluator>();
  Execution::GreedyController controller(evaluator);
  controller.connect(&engine);
      
//    Execution::MyopicMessageTaskTerminator messageTaskTerminator;
//    messageTaskTerminator.connect(&engine);

  Execution::Recorder recorder;
//  Execution::Recorder recorder(std::cerr);
  recorder.subscribe(&engine);

  GIVEN( "A 1-1 assignment" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_0; Process_1; expected := 1\n"
      "Instance_1; Process_2;\n"
    ;

    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with a recorder" ) {
      dataProvider->setEndTime(0);
      engine.run(std::move(scenario));
      THEN( "The task is started after one message is received" ) {
        auto taskLog = recorder.find(nlohmann::json{{"nodeId","WaitTask" }, {"state","ENTERED" }});
        REQUIRE( taskLog.size() == 1);
        REQUIRE( taskLog[0]["data"]["received"] == 1);
      }
    }
  }

  GIVEN( "A 2-1 assignment" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_0; Process_1; expected := 2\n"
      "Instance_1; Process_2;\n"
      "Instance_2; Process_2;\n"
    ;

    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with a recorder" ) {
      dataProvider->setEndTime(0);
      engine.run(std::move(scenario));
      THEN( "The task is started after one message is received" ) {
        auto taskLog = recorder.find(nlohmann::json{{"nodeId","WaitTask" }, {"state","ENTERED" }});
        REQUIRE( taskLog.size() == 1);
        REQUIRE( taskLog[0]["data"]["received"] == 2);
      }
    }
  }

  GIVEN( "An unbalanced assignment" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_0; Process_1; expected := 1\n"
      "Instance_1; Process_2;\n"
      "Instance_2; Process_2;\n"
    ;

    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with a recorder" ) {
      dataProvider->setEndTime(0);
      engine.run(std::move(scenario));
      THEN( "The task is started after one message is received" ) {
        auto taskLog = recorder.find(nlohmann::json{{"nodeId","WaitTask" }, {"state","ENTERED" }});
        REQUIRE( taskLog.size() == 1);
        REQUIRE( taskLog[0]["data"]["received"] >= 1);
        // one message may be withdrawn
      }
    }
  }
}


SCENARIO( "Messages addressed to the instance an event subprocess belongs to", "[execution][eventsubprocess][message]" ) {
  const std::string modelFile = "tests/execution/eventsubprocess/Addressed_event_subprocess.bpmn";
  REQUIRE_NOTHROW( Model::Model(modelFile) );
  auto model = std::make_shared<const Model::Model>(modelFile);

  // no controller is connected, so that a message is delivered only if its delivery is not a decision
  Execution::Engine engine(model);
  Execution::Recorder recorder;
  recorder.subscribe(&engine);

  GIVEN( "Two instances with a non-interrupting event subprocess and two messages addressed to the second one" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_0; Process_1; expected := 1\n"
      "Instance_1; Process_1; expected := 2\n"
      "Instance_2; Process_2;\n"
      "Instance_3; Process_2;\n"
    ;

    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started without a controller" ) {
      dataProvider->setEndTime(0);
      engine.run(std::move(scenario));
      THEN( "Both messages are delivered to the instance addressed and none to the other one" ) {
        auto taskLog = recorder.find(nlohmann::json{{"nodeId","WaitTask" }, {"state","ENTERED" }});
        REQUIRE( taskLog.size() == 1);
        REQUIRE( taskLog[0]["instanceId"] == "Instance_1");
        REQUIRE( taskLog[0]["data"]["received"] == 2);
      }
      THEN( "The event subprocesses triggered have identifiers of their own" ) {
        auto endLog = recorder.find(nlohmann::json{{"nodeId","EndEventSubProcess" }, {"state","ENTERED" }});
        REQUIRE( endLog.size() == 2);
        REQUIRE( endLog[0]["instanceId"] == "Instance_1^EventSubProcess#1");
        REQUIRE( endLog[1]["instanceId"] == "Instance_1^EventSubProcess#2");
      }
    }
  }
}

SCENARIO( "Event subprocess with an attribute assigned by the model", "[execution][eventsubprocess]" ) {
  const std::string modelFile = "tests/execution/eventsubprocess/Non-interrupting_escalation_with_attribute.bpmn";
  REQUIRE_NOTHROW( Model::Model(modelFile) );
  GIVEN( "A single instance with no input values" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_1; Process_1;\n"
    ;

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with a recorder" ) {
      Execution::Engine engine(model);
      Execution::InstantEntry entryHandler;
      entryHandler.connect(&engine);
      Execution::Recorder recorder;
      recorder.subscribe(&engine);
      engine.run(std::move(scenario));

      THEN( "The attribute takes the value the model assigns when the event subprocess is created" ) {
        // the first instance is created when the process starts at time 0, the second when the first is
        // triggered at time 1; both are triggered at time 1 and keep the values they were created with
        auto startLog = recorder.find(nlohmann::json{{"nodeId","EscalationStartEvent_1"},{"state","COMPLETED"}}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( startLog.size() == 2 );
        REQUIRE( startLog[0]["status"]["timestamp"] == 1 );
        REQUIRE( startLog[0]["status"]["triggered"] == 100 );
        REQUIRE( startLog[1]["status"]["timestamp"] == 1 );
        REQUIRE( startLog[1]["status"]["triggered"] == 101 );
      }
    }
  }
}

SCENARIO( "Event subprocess within a subprocess with data", "[execution][eventsubprocess]" ) {
  const std::string modelFile = "tests/execution/eventsubprocess/Subprocess_with_data_and_event_subprocess.bpmn";
  REQUIRE_NOTHROW( Model::Model(modelFile) );
  GIVEN( "A single instance whose subprocess escalates at time 1" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_1; Process_1; timestamp := 0\n"
    ;

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);

    WHEN( "The engine is started with a recorder" ) {
      Execution::Engine engine(model);
      Execution::InstantEntry entryHandler;
      entryHandler.connect(&engine);
      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&engine);
      engine.run(dataProvider->createScenario());

      THEN( "The event subprocess reads the data of the subprocess it belongs to" ) {
        auto startLog = recorder.find(nlohmann::json{{"nodeId","EscalationStartEvent_1"},{"state","COMPLETED"}}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( startLog.size() == 1 );
        REQUIRE( startLog[0]["status"]["received"] == 7 );
      }
      THEN( "The process completes" ) {
        auto processLog = recorder.find(nlohmann::json{{"state","DONE"}}, nlohmann::json{{"nodeId",nullptr }, {"event",nullptr },{"decision",nullptr }});
        REQUIRE( processLog.size() == 1 );
      }
    }

    WHEN( "The system state is copied while the event subprocess is pending and the run is resumed" ) {
      Execution::Engine engine(model);
      Execution::InstantEntry entryHandler;
      entryHandler.connect(&engine);
      dataProvider->setEndTime(0);
      engine.run(dataProvider->createScenario(), 0);

      Execution::Engine resumed(model);
      Execution::InstantEntry resumedEntryHandler;
      resumedEntryHandler.connect(&resumed);
      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&resumed);
      resumed.initializeSystemState(dataProvider->createScenario(), engine.getSystemState());
      // a finite time bound turns a run that does not end into a failed assertion instead of a hang
      dataProvider->setEndTime(100);
      resumed.resume();

      THEN( "The run ends well before the time bound" ) {
        REQUIRE( (double)resumed.getSystemState()->getTime() < 100.0 );
      }
      THEN( "The copied event subprocess reads the data of the subprocess it belongs to" ) {
        auto startLog = recorder.find(nlohmann::json{{"nodeId","EscalationStartEvent_1"},{"state","COMPLETED"}}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( startLog.size() == 1 );
        REQUIRE( startLog[0]["status"]["received"] == 7 );
      }
      THEN( "The process completes" ) {
        auto processLog = recorder.find(nlohmann::json{{"state","DONE"}}, nlohmann::json{{"nodeId",nullptr }, {"event",nullptr },{"decision",nullptr }});
        REQUIRE( processLog.size() == 1 );
      }
    }
  }
}

SCENARIO( "Failing process with a pending event subprocess", "[execution][eventsubprocess]" ) {
  const std::string modelFile = "tests/execution/eventsubprocess/Failing_process_with_pending_event_subprocess.bpmn";
  REQUIRE_NOTHROW( Model::Model(modelFile) );

  GIVEN( "A single instance with no input values" ) {

    std::string csv =
      "INSTANCE_ID; NODE_ID; INITIALIZATION\n"
      "Instance_1; Process_1;\n"
    ;

    auto model = std::make_shared<const Model::Model>(modelFile);
    auto dataProvider = std::make_shared<Execution::StaticDataProvider>(model, csv);
    auto scenario = dataProvider->createScenario();

    WHEN( "The engine is started with a recorder" ) {
      Execution::Engine engine(model);
      Execution::InstantEntry entryHandler;
      entryHandler.connect(&engine);
      Execution::Recorder recorder;
//      Execution::Recorder recorder(std::cerr);
      recorder.subscribe(&engine);
      engine.run(std::move(scenario));
      THEN( "The token at the start event of the event subprocess is withdrawn before the process fails" ) {
        auto startLog = recorder.find(nlohmann::json{{"nodeId","EscalationStartEvent_1"}}, nlohmann::json{{"event",nullptr },{"decision",nullptr }});
        REQUIRE( startLog.back()["state"] == "WITHDRAWN" );

        auto processLog = recorder.find(nlohmann::json{}, nlohmann::json{{"nodeId",nullptr },{"event",nullptr },{"decision",nullptr }});
        REQUIRE( processLog[processLog.size()-2]["state"] == "FAILING" );
        REQUIRE( processLog.back()["state"] == "FAILED" );
      }
    }
  }
}
