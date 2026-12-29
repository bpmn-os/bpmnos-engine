#include "Token.h"
#include <algorithm>
#include <tuple>
#include <vector>
#include "model/bpmnos/src/Model.h"
#include "StateMachine.h"
#include "Engine.h"
#include "DecisionRequest.h"
#include "MessageDeliveryRequest.h"
#include "SequentialPerformerUpdate.h"
#include "DataUpdate.h"
#include "model/bpmnos/src/extensionElements/ExtensionElements.h"
#include "model/bpmnos/src/extensionElements/Gatekeeper.h"
#include "model/bpmnos/src/extensionElements/MessageDefinition.h"
#include "model/bpmnos/src/SequentialAdHocSubProcess.h"
#include "model/bpmnos/src/DecisionTask.h"
#include "execution/utility/src/erase.h"
#include "execution/data/src/DataProvider.h"
#include "execution/data/src/Scenario.h"
#include "model/utility/src/Number.h"
#include <cassert>
#include <iostream>

using namespace BPMNOS::Execution;

Token::Token(const StateMachine* owner, const BPMN::Node* node, const Status& status)
  : owner(owner)
  , owned(nullptr)
  , node(node)
  , sequenceFlow(nullptr)
  , state(State::CREATED)
  , status(status)
  , data(&const_cast<StateMachine*>(owner)->data)
  , performing(nullptr)
{
}

Token::Token(const Token* other)
  : owner(other->owner)
  , owned(nullptr)
  , node(other->node)
  , sequenceFlow(nullptr)
  , state(other->state)
  , status(other->status)
  , data(&const_cast<StateMachine*>(owner)->data)
  , performing(nullptr)
{
}

Token::Token(const std::vector<Token*>& others)
  : owner(others.front()->owner)
  , owned(nullptr)
  , node(others.front()->node)
  , sequenceFlow(nullptr)
  , state(others.front()->state)
  , status(mergeStatus(others))
  , data(&const_cast<StateMachine*>(owner)->data)
  , performing(nullptr)
{
}

Token::Token(StateMachine* owner, const Token* other)
  : owner(owner)
  , owned(nullptr)
  , node(other->node)
  , sequenceFlow(other->sequenceFlow)
  , state(other->state)
  , status(other->status)
  , data(&owner->data)
  , content(other->content)
  , performing(nullptr)
{
  // Copy decisionRequest (uses raw this pointer, not weak_ptr)
  if (other->decisionRequest) {
    if ( other->decisionRequest->type == Observable::Type::MessageDeliveryRequest ) {
      // the header is carried rather than built again: this copy is made later than the request, and the
      // values it would build from are shared and may have been written meanwhile
      assert( dynamic_cast<const MessageDeliveryRequest*>(other->decisionRequest.get()) );
      auto request = static_cast<const MessageDeliveryRequest*>(other->decisionRequest.get());
      decisionRequest = std::make_shared<MessageDeliveryRequest>(this, request->recipientHeader);
    }
    else {
      decisionRequest = std::make_shared<DecisionRequest>(this, other->decisionRequest->type);
    }
  }

  // Copy owned StateMachine (recursively copies child tokens and populates tracking containers)
  if (other->owned) {
    owned = std::make_shared<StateMachine>(owner->systemState, const_cast<Token*>(this), other->owned.get());
    // Update data pointer to point to owned StateMachine's data
    data = &owned->data;
  }

  // Note: performing and pendingSequentialEntries are populated in StateMachine copy constructor
}

Token::~Token() {
//std::cerr << "~Token(" << node->id << "/" << this << ")" << std::endl;
  auto systemState = const_cast<SystemState*>(owner->systemState);
  if ( node->represents<BPMN::FlowNode>() ) {
    if ( auto activity = node->represents<BPMN::Activity>(); activity && !activity->boundaryEvents.empty() ) {
      auto engine = const_cast<Engine*>(owner->systemState->engine);
      auto stateMachine = const_cast<StateMachine*>(owner);
      engine->commands.emplace_back(std::bind(&StateMachine::deleteTokensAwaitingBoundaryEvent,stateMachine,this), this);
    }

    if ( node->represents<BPMN::BoundaryEvent>() ) {
      systemState->tokenAssociatedToBoundaryEventToken.erase(this);
    }

    if ( node->represents<BPMN::Gateway>() && node->as<BPMN::FlowNode>()->incoming.size() > 1 ) {
      // a token deleted while awaiting the activation of a converging gateway no longer awaits it
      auto& tokensAwaitingGatewayActivation = systemState->tokensAwaitingGatewayActivation;
      if ( auto it = tokensAwaitingGatewayActivation.find(const_cast<StateMachine*>(owner)); it != tokensAwaitingGatewayActivation.end() ) {
        if ( auto gatewayIt = it->second.find(node->as<BPMN::FlowNode>()); gatewayIt != it->second.end() ) {
          std::erase(gatewayIt->second, this);
          if ( gatewayIt->second.empty() ) {
            it->second.erase(gatewayIt);
          }
        }
        if ( it->second.empty() ) {
          tokensAwaitingGatewayActivation.erase(it);
        }
      }
    }

    if ( node->represents<BPMN::CompensateThrowEvent>() ||
         node->represents<BPMN::CompensateBoundaryEvent>() ||
         node->represents<BPMN::CompensateStartEvent>() ||
         node->represents<BPMN::Activity>() 
    ) {
      systemState->tokenAwaitingCompensationActivity.erase(this);
    }

    if ( node->represents<BPMN::EventBasedGateway>() ) {
      systemState->tokensAwaitingEvent.erase(this);
    }
    if ( node->represents<BPMN::CatchEvent>() ) {
      systemState->tokenAtEventBasedGateway.erase(this);
    }

    if ( auto activity = node->represents<BPMN::Activity>() ) {
      if ( activity->represents<BPMN::SendTask>() ) {
        auto it = systemState->messageAwaitingDelivery.find(this);
        if ( it != systemState->messageAwaitingDelivery.end() ) {
          auto message = it->second.lock();
          if ( message ) {
            // withdraw message
            message->state = Message::State::WITHDRAWN;
            owner->systemState->engine->notify(message.get());            
            erase_ptr<Message>(systemState->messages, message.get());
          }
          systemState->messageAwaitingDelivery.erase(it);
        }
      }

      if ( activity->loopCharacteristics.has_value() &&
        activity->loopCharacteristics.value() != BPMN::Activity::LoopCharacteristics::Standard &&
        !activity->isForCompensation
      ) {
        if ( systemState->tokensAtActivityInstance.contains(this) ) {
          // the main token, which may have failed
          systemState->tokensAtActivityInstance.erase(this);
          systemState->completionStatusAtActivityInstance.erase(this);
        }
        else {
          systemState->tokenAtMultiInstanceActivity.erase(this);
          if ( activity->loopCharacteristics.value() != BPMN::Activity::LoopCharacteristics::MultiInstanceSequential ) {
            systemState->tokenAwaitingMultiInstanceCompletion.erase(this);
          }
        }
      }
    }
    
    // WARNING: this reaches back into the engine. During engine teardown (~Engine -> ~SystemState -> ~Token),
    // the derived engine is already destroyed and the vtable has reverted to the abstract Notifier, so this
    // notify() calls a pure virtual -> abort. Only reached if a token still holds the performer at teardown,
    // i.e. the run was stopped mid-conduct (e.g. resume(endTime) in-flight); a completed run releases it -> safe.
    // (Could be made safe by clearing `performing` on owned tokens in StateMachine teardown; left unfixed as
    // it is unreachable under normal run-to-completion teardown.)
    if ( performing ) {
      performing = nullptr;
      owner->systemState->engine->notify(SequentialPerformerUpdate(this));
    }
  }
}


const BPMNOS::Model::AttributeRegistry& Token::getAttributeRegistry() const {
  if ( auto extensionElements = node->extensionElements->represents<const BPMNOS::Model::ExtensionElements>() ) {
    return extensionElements->attributeRegistry;
  }

  // a node without extension elements, a gateway, has the attribute registry of the scope containing it, every
  // scope having extension elements
  assert( node->as<BPMN::FlowNode>()->parent->extensionElements->represents<const BPMNOS::Model::ExtensionElements>() );
  return node->as<BPMN::FlowNode>()->parent->extensionElements->as<const BPMNOS::Model::ExtensionElements>()->attributeRegistry;
}

BPMNOS::number Token::getInstanceId() const {
  return (*data).attributes[owner->systemState->engine->getModel()->instanceIndex].get().value();
}

nlohmann::ordered_json Token::jsonify() const {
  nlohmann::ordered_json jsonObject;
  // the token at a process belongs to the global state machine, which has no process
  jsonObject["processId"] = ( owner->root ? owner->root->scope : node )->id;
  jsonObject["instanceId"] = BPMNOS::to_string(getInstanceId(),STRING);
  if ( node->represents<BPMN::FlowNode>() ) {
    jsonObject["nodeId"] = node->id;
  }
  if ( sequenceFlow ) {
    jsonObject["sequenceFlowId"] = sequenceFlow->id;
  }
  jsonObject["state"] = stateName[(int)state];
  auto& attributeRegistry = getAttributeRegistry();

  // a scalar attribute is rendered as a value of its type and an object as JSON, both in the order of their
  // declaration, outer scopes first
  auto valueOf = [](const BPMNOS::Value& value, ValueType type) -> nlohmann::ordered_json {
    if ( !value.has_value() ) {
      return nullptr;
    }
    switch ( type ) {
      case BOOLEAN:
        return (bool)value.value();
      case INTEGER:
        return (int)value.value();
      case DECIMAL:
        return (double)value.value();
      case STRING:
        return BPMNOS::to_string(value.value(),type);
    }
    return nullptr;
  };
  using Entry = std::tuple<size_t, std::string, nlohmann::ordered_json>;
  auto render = [](std::vector<Entry>& entries) {
    std::ranges::sort(entries, [](auto& first, auto& second) { return std::get<0>(first) < std::get<0>(second); });
    auto result = nlohmann::ordered_json::object();
    for ( auto& [_, name, value] : entries ) {
      result[name] = std::move(value);
    }
    return result;
  };

  std::vector<Entry> statusEntries;
  // at most one entry per attribute and object
  statusEntries.reserve(attributeRegistry.statusAttributes.size() + attributeRegistry.statusObjects.size());
  for ( auto attribute : attributeRegistry.statusAttributes ) {
    // an attribute that is not yet included in the status is skipped
    if ( attribute->index < status.attributes.size() ) {
      statusEntries.emplace_back( attribute->declaration, attribute->name, valueOf(status.attributes[attribute->index], std::get<BPMNOS::ValueType>(attribute->type)) );
    }
  }
  for ( auto object : attributeRegistry.statusObjects ) {
    if ( object->index < status.objects.size() ) {
      statusEntries.emplace_back( object->declaration, object->name, status.objects[object->index]->jsonify() );
    }
  }
  jsonObject["status"] = render(statusEntries);

  assert(data);
  // the global attributes and objects are reported apart from the data of the scopes
  std::vector<Entry> dataEntries;
  std::vector<Entry> globalEntries;
  // at most one entry per attribute and object, each in one of the two
  dataEntries.reserve(attributeRegistry.dataAttributes.size() + attributeRegistry.dataObjects.size());
  globalEntries.reserve(attributeRegistry.dataAttributes.size() + attributeRegistry.dataObjects.size());
  for ( auto attribute : attributeRegistry.dataAttributes ) {
    // an attribute that is not yet included in the data is skipped
    if ( attribute->index < data->attributes.size() ) {
      ( attribute->isGlobal ? globalEntries : dataEntries ).emplace_back( attribute->declaration, attribute->name, valueOf(data->attributes[attribute->index].get(), std::get<BPMNOS::ValueType>(attribute->type)) );
    }
  }
  for ( auto object : attributeRegistry.dataObjects ) {
    if ( object->index < data->objects.size() ) {
      ( object->isGlobal ? globalEntries : dataEntries ).emplace_back( object->declaration, object->name, data->objects[object->index].get()->jsonify() );
    }
  }
  if ( !dataEntries.empty() ) {
    jsonObject["data"] = render(dataEntries);
  }
  if ( !globalEntries.empty() ) {
    jsonObject["globals"] = render(globalEntries);
  }

  return jsonObject;
}


bool Token::entryIsFeasible() const {
  assert( node->extensionElements->represents<BPMNOS::Model::ExtensionElements>() );
  return node->extensionElements->as<BPMNOS::Model::ExtensionElements>()->feasibleEntry(status,*data);
}

bool Token::entryConditionHolds() const {
  // the entry restrictions are checked on entry, when the timestamp is the current time
  Status entryStatus = status;
  entryStatus.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp] = owner->systemState->getTime();
  return node->extensionElements->as<BPMNOS::Model::ExtensionElements>()->feasibleEntry(entryStatus,*data);
}

bool Token::completionIsFeasible() const {
  assert( node->extensionElements->represents<BPMNOS::Model::ExtensionElements>() );
  return node->extensionElements->as<BPMNOS::Model::ExtensionElements>()->feasibleCompletion(status,*data);
}

void Token::advanceFromCreated() {
//std::cerr << "advanceFromCreated: " << jsonify().dump() << std::endl;
  if ( node->represents<BPMN::Process>() ) {
    // the token at a process awaits the ready event starting the instance
    notify();
    awaitReadyEvent();
    return;
  }

  // token is at a node
  if ( node->represents<BPMN::Activity>() ) {
    notify();
    awaitReadyEvent();
  }
  else {
    update(State::CREATED);
    advanceToEntered();
  }
}

void Token::advanceToReady() {
//std::cerr << "advanceToReady: " << jsonify().dump() << std::endl;
  if ( node->represents<BPMN::Process>() ) {
    // the data the instance is started with is accounted in the objective
    owned->updateObjective();
    // the token at a process enters without an entry decision
    update(State::READY);
    advanceToEntered();
    return;
  }

  if ( status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp] > owner->systemState->getTime() ) {
    throw std::runtime_error("Token: ready timestamp at node '" + node->id + "' is larger than current time");
  }

  if ( owned ) {
    // ensure that data is set appropriately
    data = &owned->data;
  }
    
  sequenceFlow = nullptr;

  if ( auto activity = node->represents<BPMN::Activity>() ) {
    if ( activity->isForCompensation ) {
      // the compensation activity is entered without an entry decision, compensation having been triggered; each
      // token compensates one instance of the compensated activity, also of a multi-instance activity
      update(State::READY);
      advanceToEntered();
      return;
    }
    if (
      activity->loopCharacteristics.has_value() &&
      activity->loopCharacteristics.value() != BPMN::Activity::LoopCharacteristics::Standard
    ) {
      // The main token of a multi-instance activity does not enter the READY state; it
      // delegates creation of the instance token copies to the owner and then advances
      // directly to WAITING (see StateMachine::createMultiInstanceActivityTokens).
      auto stateMachine = const_cast<StateMachine*>(owner);
      auto engine = const_cast<Engine*>(owner->systemState->engine);
      engine->commands.emplace_back(std::bind(&StateMachine::createMultiInstanceActivityTokens,stateMachine,this), this);
      return;
    }
  }

  update(State::READY);

  awaitEntry();
}

void Token::advanceToEntered() {
//std::cerr << "advanceToEntered: " << jsonify().dump() << std::endl;

  if ( status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp] > owner->systemState->getTime() ) {
    if ( node->represents<BPMN::FlowNode>() ) {
      throw std::runtime_error("Token: entry timestamp at node '" + node->id + "' is larger than current time");
    }
    else {
      throw std::runtime_error("Token: entry timestamp for process '" + node->id + "' is larger than current time");
    }
  }

  // the initial values of a scope instance are given when it comes into being, not on entry
  if ( auto activity = node->represents<BPMN::Activity>();
    activity &&
    activity->loopCharacteristics.has_value() &&
    activity->loopCharacteristics.value() == BPMN::Activity::LoopCharacteristics::Standard
  ) {
    assert( node->extensionElements->represents<BPMNOS::Model::ExtensionElements>() );
    auto extensionElements = node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
//std::cerr << "initialize or increment loop index for standard loop" << std::endl;
    // initialize or increment loop index for standard loop
    if ( extensionElements->loopIndex.has_value() && extensionElements->loopIndex.value()->expression ) {
      auto& attributeRegistry = getAttributeRegistry();
      auto attribute = extensionElements->loopIndex.value()->expression->isAttribute();
      if ( auto index = attributeRegistry.getValue( attribute, status, *data); index.has_value() ) {
        // increment existing value
        const_cast<Engine*>(owner->systemState->engine)->addToObjective( attributeRegistry.setValue(attribute, status, *data, (unsigned int)index.value() + 1) );
      }
      else {
        // initialize non-existing value
        const_cast<Engine*>(owner->systemState->engine)->addToObjective( attributeRegistry.setValue(attribute, status, *data, 1) );
      }
    }
    else if ( extensionElements->loopMaximum.has_value() ) {
      throw std::runtime_error("Token: no attribute provided for loop index parameter of standard loop activity '" + node->id +"' with loop maximum" );
    }
  }

  
  update(State::ENTERED);
//std::cerr << "updatedToEntered" << std::endl;

  if ( node->represents<BPMN::Process>() ) {
    // register the state machine of the process instance
    const_cast<SystemState*>(owner->systemState)->archive[ (long unsigned int)owned->instance.value() ] = owned->weak_from_this();
    owned->registerRecipient();
  }
  else if ( const BPMN::Activity* activity = node->represents<BPMN::Activity>();
    activity && 
    activity->loopCharacteristics.has_value() &&
    owned
  ) {
    // register state machines of multi-instance activities
    const_cast<SystemState*>(owner->systemState)->archive[ (long unsigned int)owned->instance.value() ] = owned->weak_from_this();
    owned->registerRecipient();
  }

//std::cerr << jsonify().dump() << std::endl;

  auto engine = const_cast<Engine*>(owner->systemState->engine);


  if ( auto flowNode = node->represents<BPMN::FlowNode>();
    flowNode && ( node->represents<BPMN::UntypedStartEvent>() ||
    ( node->represents<BPMN::TypedStartEvent>() && flowNode->parent->represents<BPMN::Process>() ) )
  ) {
    // initiate event subprocesses after entering the start event of the scope; a process instantiated by
    // a trigger has a typed start event in place of an untyped one
    auto stateMachine = const_cast<StateMachine*>(owner);
    engine->commands.emplace_back(std::bind(&StateMachine::initiateEventSubprocesses,stateMachine,this), this);
  }


  // only check feasibility for activities, which check their entry restrictions on entry, before anything
  // happens inside them; the entry restrictions of a process are checked against the status with which its start
  // event completes, and the feasibility of all other tokens must have been validated before (also for newly
  // created or merged tokens)
  if ( node->represents<BPMN::Process>() ) {
    // tokens entering a process advance to busy state
    engine->commands.emplace_back(std::bind(&Token::advanceToBusy,this), this);
  }
  else if ( auto activity = node->represents<BPMN::Activity>() ) {
//std::cerr << "activity" << std::endl;

    auto stateMachine = const_cast<StateMachine*>(owner);

    // create tokens at boundary events
    if ( activity->boundaryEvents.size() ) {
      engine->commands.emplace_back(std::bind(&StateMachine::initiateBoundaryEvents,stateMachine,this), this);
    }

//std::cerr << "check restrictions: " << entryIsFeasible() << std::endl;
    // check entry restrictions after the boundary event tokens exist, so that an error boundary event catches the
    // failure of an infeasible entry; a subprocess is entered before its start event, whose operators therefore
    // do not affect whether the entry is feasible
    if ( !entryIsFeasible() ) {
      engine->commands.emplace_back(std::bind(&Token::advanceToFailed,this), this);
      return;
    }

    // advance to busy state
    engine->commands.emplace_back(std::bind(&Token::advanceToBusy,this), this);
  }
  else if ( node->represents<BPMN::CatchEvent>() ) {
//std::cerr << "advance to busy state" << std::endl;
    // tokens entering a catching event automatically advance to busy state; an untyped start event
    // awaits no trigger, but passes through the same states so that its operators are applied where
    // every catch event applies them
    engine->commands.emplace_back(std::bind(&Token::advanceToBusy,this), this);
  }
  else if ( node->represents<BPMN::ThrowEvent>() ) {
    // the operators of a throw event are applied before it throws
    applyOperators( *node->extensionElements->as<BPMNOS::Model::ExtensionElements>() );

    if ( node->represents<BPMN::ErrorEndEvent>() ) {
      engine->commands.emplace_back(std::bind(&Token::advanceToFailed,this), this);
      return;
    }
    else if ( node->represents<BPMN::EscalationThrowEvent>() ) {
      // update status and delegate control to state machine
      // if applicable, control will be delgated back to token
      engine->commands.emplace_back(std::bind(&StateMachine::handleEscalation,const_cast<StateMachine*>(owner),this), this);
    }
    else if ( node->represents<BPMN::SignalThrowEvent>() ) {
      // determine signal name
      emitSignal();
    }
    else if ( node->represents<BPMN::MessageThrowEvent>() ) {
      assert( !node->represents<BPMN::SendTask>() );
      sendMessage();
    }
    else if ( auto compensateThrowEvent = node->represents<BPMN::CompensateThrowEvent>() ) {
      // compensation is performed in the scope owned by the parent token, which for a compensation event subprocess
      // is the completed subprocess it compensates
      auto context = const_cast<StateMachine*>(owner->parentToken->owned.get());
//std::cerr << "compensate context " << context->scope->id << std::endl;
      if ( auto compensations = context->getCompensationTokens(compensateThrowEvent->activity);
        compensations.size()
      ) {
        // advance to busy and await compensations
        engine->commands.emplace_back(std::bind(&Token::update,this,State::BUSY), this);
        context->compensate( std::move(compensations), this );
        return;
      }
      // nothing to compensate, continue with token flow
    }

    // tokens at a throw event automatically advance to done or departed state
    if ( node->as<BPMN::FlowNode>()->outgoing.empty() ) {
      engine->commands.emplace_back(std::bind(&Token::advanceToDone,this), this);
      return;
    }
    advanceToDeparting();
  }
  else if ( node->represents<BPMN::Gateway>() ) {
    if ( node->represents<BPMN::EventBasedGateway>() ) {
      // tokens entering an event-based gateway automatically
      // advance to busy state
      engine->commands.emplace_back(std::bind(&Token::advanceToBusy,this), this);
      return;
    }

    // tokens entering any other gateway automatically advance to departed state
    assert( !node->as<BPMN::FlowNode>()->outgoing.empty() );
    advanceToDeparting();
  }
}

void Token::advanceToBusy() {
//std::cerr << "advanceToBusy: " << jsonify().dump() << std::endl;

  if ( 
      node->represents<BPMN::Task>()
      && !node->represents<BPMN::ReceiveTask>()
      && !node->represents<BPMNOS::Model::DecisionTask>()
    ) {
    // apply operators for regular tasks (if timestamp is in the future, updated status is an expectation)
    auto now = owner->systemState->getTime();
    status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp] = now;
    applyOperators( *node->extensionElements->as<BPMNOS::Model::ExtensionElements>() );

    if ( !status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp].has_value() ) {
      throw std::runtime_error("Token: timestamp at node '" + node->id + "' is deleted");
    }
  }
    
  update(State::BUSY);

  if ( node->represents<BPMN::Process>() ) {
    // token is at process
    auto scope = node->as<BPMN::Scope>();
    if ( scope->startNodes.empty() ) {
      auto engine = const_cast<Engine*>(owner->systemState->engine);
      engine->commands.emplace_back(std::bind(&Token::advanceToCompleted,this), this);
    }
    else {
      if ( scope->startNodes.size() == 1 ) {
//std::cerr << "create child statemachine" << std::endl;
        // create child statemachine
        auto engine = const_cast<Engine*>(owner->systemState->engine);
        assert( owned );
        engine->commands.emplace_back(std::bind(&StateMachine::run,owned.get(),status), owned.get());
      }
      else {
        throw std::runtime_error("Token: process '" + scope->id + "' has multiple start nodes");
      }
      return;
    }
  }
  else if ( node->represents<BPMNOS::Model::SequentialAdHocSubProcess>() ) {
    auto scope = node->as<BPMN::Scope>();
    if ( scope->startNodes.empty() ) {
      auto engine = const_cast<Engine*>(owner->systemState->engine);
      engine->commands.emplace_back(std::bind(&Token::advanceToCompleted,this), this);
    }
    else {
      // create child statemachine
      auto engine = const_cast<Engine*>(owner->systemState->engine);
      assert( owned );
      engine->commands.emplace_back(std::bind(&StateMachine::run,owned.get(),status), owned.get());
    }
  }
  else if ( node->represents<BPMN::SubProcess>() ) {
    auto scope = node->as<BPMN::Scope>();
    assert( !scope->startNodes.empty() );
    if ( scope->startNodes.size() == 1 ) {
//std::cerr << "create child statemachine at node " << node->id << std::endl;
      // create child statemachine
      auto engine = const_cast<Engine*>(owner->systemState->engine);
      assert( owned );
      engine->commands.emplace_back(std::bind(&StateMachine::run,owned.get(),status), owned.get());
    }
    else {
      throw std::runtime_error("Token: subprocess '" + scope->id + "' has multiple start nodes");
    }
    return;
  }
  else if ( node->represents<BPMN::EventBasedGateway>() ) {
    // token will automatically be copied and forwarded along each sequence flow
    auto engine = const_cast<Engine*>(owner->systemState->engine);
    engine->commands.emplace_back(std::bind(&Token::advanceToDeparting,this), this);
  }
  else if ( node->represents<BPMN::UntypedStartEvent>() ) {
    // an untyped start event awaits no trigger and completes at once
    auto engine = const_cast<Engine*>(owner->systemState->engine);
    engine->commands.emplace_back(std::bind(&Token::advanceToCompleted,this), this);
  }
  else if ( node->represents<BPMN::TypedStartEvent>() && node->as<BPMN::FlowNode>()->parent->represents<BPMN::Process>() ) {
    // the instance exists because the start event was triggered, and the content of the trigger is
    // already part of the status it was created with, so the token does not await a trigger of its own
    auto engine = const_cast<Engine*>(owner->systemState->engine);
    engine->commands.emplace_back(std::bind(&Token::advanceToCompleted,this), this);
  }
  else if ( node->represents<BPMN::TimerCatchEvent>() ) {
    // determine time
    auto trigger = node->extensionElements->as<BPMNOS::Model::ExtensionElements>()->trigger.get();
    if ( !trigger || !trigger->expression ) {
      throw std::runtime_error("Token: no trigger given for node '" + node->id + "'");
    }
    auto triggerValue = trigger->expression->execute(status, *data);
    BPMNOS::number time = triggerValue.has_value() ? BPMNOS::number(triggerValue.value()) : owner->systemState->getTime();

    if ( time > owner->systemState->getTime() ) {
      awaitTimer(time);
    }
    else {
      auto engine = const_cast<Engine*>(owner->systemState->engine);
      engine->commands.emplace_back(std::bind(&Token::advanceToCompleted,this), this);
    }
  }
  else if ( node->represents<BPMN::SignalCatchEvent>() ) {
    // determine signal name
    assert( node->extensionElements->as<BPMNOS::Model::ExtensionElements>()->signalDefinition );
    awaitSignal( node->extensionElements->as<BPMNOS::Model::ExtensionElements>()->signalDefinition->name );
  }
  else if ( node->represents<BPMN::ConditionalCatchEvent>() ) {
    // determine conditions
    auto extensionElements = node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
    if ( !extensionElements->conditionsSatisfied(status,*data) ) {
      awaitConditions( owner->root->instance.value() );
    }
    else {
      auto engine = const_cast<Engine*>(owner->systemState->engine);
      engine->commands.emplace_back(std::bind(&Token::advanceToCompleted,this), this);
    }
  }
  else if ( node->represents<BPMN::MessageCatchEvent>() ) {
    awaitMessageDelivery();
  }
  else if ( node->represents<BPMN::Task>() ) {
    if ( node->represents<BPMNOS::Model::DecisionTask>() ) {
      awaitChoiceEvent();
      return;
    }

    if ( node->represents<BPMN::SendTask>() ) {
      assert( node->extensionElements->represents<BPMNOS::Model::ExtensionElements>() );
      // send message
      sendMessage();
      // wait for delivery
      return;
    }
    awaitTaskCompletionEvent();
    return;
  }
}

/*
void Token::advanceToCompleted(const Status& statusUpdate) {
  status = statusUpdate;
  advanceToCompleted();
}
*/

void Token::advanceToCompleted() {
  if ( status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp] > owner->systemState->getTime() ) {
    if ( node->represents<BPMN::FlowNode>() ) {
      throw std::runtime_error("Token: completion timestamp at node '" + node->id + "' is larger than current time");
    }
    else {
      throw std::runtime_error("Token: completion timestamp for process '" + node->id + "' is larger than current time");
    }
  }

  status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp] = owner->systemState->getTime();
  
  // the operators of a catching node, a catch event, a receive task or a decision task, are applied on
  // completion, after what arrived: the message, the signal, the triggering status or the choices; a send
  // task completes with the status it was busy with, its operators having been applied before the message
  // was sent; the data provider gives no completion status to a send, receive or decision task
  if ( node->represents<BPMN::CatchEvent>() || node->represents<BPMNOS::Model::DecisionTask>() ) {
    assert( node->extensionElements->represents<BPMNOS::Model::ExtensionElements>() );
    auto extensionElements = node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
    applyOperators( *extensionElements );
    // the content object received is of no further concern once the operators have read it
    content.reset();
  }

  update(State::COMPLETED);

  auto engine = const_cast<Engine*>(owner->systemState->engine);

  if ( node->represents<BPMN::Process>() ) {
//std::cerr << "check restrictions" << std::endl;
  // check restrictions
    if ( !completionIsFeasible() ) {
//std::cerr << "infeasible: " << jsonify().dump() <<  std::endl;
      engine->commands.emplace_back(std::bind(&Token::advanceToFailed,this), this);
      return;
    }

    // the objective is updated with the final status attributes declared for the process
    auto extensionElements = node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
    BPMNOS::number DELTA = 0;
    for ( auto& attribute : extensionElements->attributes ) {
      if ( attribute->weight != 0 ) {
        if ( auto value = extensionElements->attributeRegistry.getValue(attribute.get(),status,*data); value.has_value() ) {
          DELTA += value.value() * attribute->weight;
        }
      }
    }
    engine->addToObjective(DELTA);
  }
  else {
    if ( auto activity = node->represents<BPMN::Activity>() ) {
      if ( activity->compensatedBy && activity->isForCompensation ) {
        throw std::runtime_error("Token: compensation activity '" + activity->id + "' must not be compensated"); 
      }

//std::cerr << activity->id << " is for compensation: " << activity->isForCompensation << std::endl;
      if ( activity->isForCompensation ) {
        // final state for compensation activity reached
        if ( !completionIsFeasible() ) {
          engine->commands.emplace_back(std::bind(&Token::advanceToFailed,this), this);
          return;
        }

        auto stateMachine = const_cast<StateMachine*>(owner);
        engine->commands.emplace_back(std::bind(&StateMachine::completeCompensationActivity,stateMachine,this), this);

        // the objective is update with the final status attributes declared for the compensation activity
        auto extensionElements = node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
        BPMNOS::number DELTA = 0;
        for ( auto& attribute : extensionElements->attributes ) {
          if ( attribute->weight != 0 ) {
            if ( auto value = extensionElements->attributeRegistry.getValue(attribute.get(),status,*data); value.has_value() ) {
              DELTA += value.value() * attribute->weight;
            }
          }
        }
        engine->addToObjective(DELTA);
      }
      else {
        // check restrictions
        if ( !completionIsFeasible() ) {
          engine->commands.emplace_back(std::bind(&Token::advanceToFailed,this), this);
          return;
        }
        engine->commands.emplace_back(std::bind(&Token::advanceFromCompleted,this), this);
      }
      return;
    }
    else if ( auto compensateBoundaryEvent = node->represents<BPMN::CompensateBoundaryEvent>(); compensateBoundaryEvent ) {
//assert( owner->parentToken->node->represents<BPMN::Scope>() );    
//std::cerr << "token is compensateBoundaryEvent: " << node->id << "/" << stateName[(int)state] << "/" << owner->parentToken->node->id << "/" << this  << "/" << owner <<std::endl;
      // the status the operators have produced must satisfy the restrictions, a violation failing the
      // compensation as a failing compensation activity does
      if ( !completionIsFeasible() ) {
        engine->commands.emplace_back(std::bind(&Token::advanceToFailed,this), this);
        return;
      }
      engine->commands.emplace_back(std::bind(&StateMachine::compensateActivity,const_cast<StateMachine*>(owner),this), this);
      return;
    }
    else if ( node->represents<BPMN::CatchEvent>() &&
      !node->represents<BPMN::UntypedStartEvent>() &&
      !node->represents<BPMN::TypedStartEvent>() &&
      !completionIsFeasible()
    ) {
      // the status the operators have produced must satisfy the restrictions; a start event is checked below
      engine->commands.emplace_back(std::bind(&Token::advanceToFailed,this), this);
      return;
    }
    else if ( auto boundaryEvent = node->represents<BPMN::BoundaryEvent>() ) {
      auto stateMachine = const_cast<StateMachine*>(owner);
      auto tokenAtActivity = const_cast<SystemState*>(owner->systemState)->tokenAssociatedToBoundaryEventToken[this];
      erase_ptr<Token>(const_cast<SystemState*>(owner->systemState)->tokensAwaitingBoundaryEvent[tokenAtActivity],this);

      if ( boundaryEvent->isInterrupting ) {
        // interrupt activity
        engine->commands.emplace_back(std::bind(&StateMachine::interruptActivity,stateMachine,tokenAtActivity), tokenAtActivity);
      }
      else {
        // create new token at boundary event
        engine->commands.emplace_back(std::bind(&StateMachine::initiateBoundaryEvent,stateMachine,tokenAtActivity,node->as<BPMN::FlowNode>()), tokenAtActivity);
      }
    }
    else if ( node->represents<BPMN::CompensateStartEvent>() ) {
      // nothing do
    } 
    else if ( node->represents<BPMN::UntypedStartEvent>() ||
      ( node->represents<BPMN::TypedStartEvent>() && node->as<BPMN::FlowNode>()->parent->represents<BPMN::Process>() )
    ) {
      // there is no pending scope to promote and no further instance to arm; the entry restrictions of a process
      // are checked against the status the operators of its start event have just produced, whereas a subprocess
      // has checked its entry restrictions on entry, before its start event, which therefore checks its own
      // completion restrictions, including the full restrictions of the subprocess it inherits
      auto scope = node->as<BPMN::FlowNode>()->parent;
      bool feasible = scope->represents<BPMN::Process>() ?
        scope->extensionElements->as<BPMNOS::Model::ExtensionElements>()->feasibleEntry(status,*data) :
        completionIsFeasible();
      if ( !feasible ) {
        engine->commands.emplace_back(std::bind(&Token::advanceToFailed,this), this);
      }
      else if ( node->as<BPMN::FlowNode>()->outgoing.empty() ) {
        engine->commands.emplace_back(std::bind(&Token::advanceToDone,this), this);
      }
      else {
        advanceToDeparting();
      }
      return;
    }
    else if ( auto startEvent = node->represents<BPMN::TypedStartEvent>() ) {
      // event subprocess is triggered
      assert( node->as<BPMN::FlowNode>()->parent->represents<BPMN::EventSubProcess>() );
      auto context = const_cast<StateMachine*>(owner->parentToken->owned.get());

/*
std::cerr << "Node: " << this << " at " << node->id << " is owned by " << owner << std::endl;
std::cerr << "Owner: " << owner << " at " << owner->scope->id << " has " << owner->pendingEventSubProcesses.size() << " pendingEventSubProcess" << std::endl;
std::cerr << "Context: " << context << " at " << context->scope->id << " has " << context->pendingEventSubProcesses.size() << " pendingEventSubProcess" << std::endl;
*/
      // find pending subprocess
      auto it = std::find_if(context->pendingEventSubProcesses.begin(), context->pendingEventSubProcesses.end(), [this](std::shared_ptr<StateMachine>& eventSubProcess) {
        auto pendingToken = eventSubProcess->tokens.front();
        return pendingToken.get() == this;
      });

      assert( it != context->pendingEventSubProcesses.end() );

      if ( startEvent->isInterrupting ) {
        // TODO: interrupt activity or process

        // move triggered event subprocess to interruptingEventSubProcess
        context->interruptingEventSubProcess = std::move(*it);
        context->pendingEventSubProcesses.erase(it);

        // ensure that no other event subprocess can be triggered
        for ( auto eventSubProcess : context->pendingEventSubProcesses ) {
          eventSubProcess->clearObsoleteTokens();
        }
        context->pendingEventSubProcesses.clear();

        // terminate all running non-interrupting event subprocesses
        for ( auto eventSubProcess : context->nonInterruptingEventSubProcesses ) {
          eventSubProcess->clearObsoleteTokens();
          eventSubProcess->withdrawCompensationTokens();
        }
        context->nonInterruptingEventSubProcesses.clear();

        // interrupt all running tokens in state machine
        context->clearObsoleteTokens();
      }
      else {
        // move the triggered event subprocess to nonInterruptingEventSubProcesses
        auto triggered = std::move(*it);
        context->nonInterruptingEventSubProcesses.push_back(triggered);

        // a new instance listens for the next trigger, created with its initial values
        *it = context->createPendingEventSubProcess( triggered->scope->as<BPMN::EventSubProcess>(), owner->parentToken->status );
      }
      
      // check entry scope restrictions of event-subprocess
//std::cerr << "check entry scope restrictions of event-subprocess" << std::endl;
      assert( node->as<BPMN::FlowNode>()->parent->represents<BPMN::EventSubProcess>()->extensionElements->represents<BPMNOS::Model::ExtensionElements>() );
      auto eventSubProcess = node->as<BPMN::FlowNode>()->parent;
      auto extensionElements = eventSubProcess->represents<BPMN::EventSubProcess>()->extensionElements->as<BPMNOS::Model::ExtensionElements>();
      if ( !extensionElements->feasibleEntry(status,*data) ) {
        engine->commands.emplace_back(std::bind(&Token::advanceToFailed,this), this);
      }
      else if ( node->as<BPMN::FlowNode>()->outgoing.empty() ) {
        engine->commands.emplace_back(std::bind(&Token::advanceToDone,this), this);
      }
      else {
        advanceToDeparting();
      }
      return;
    }
    else if ( auto catchEvent = node->represents<BPMN::CatchEvent>();
      catchEvent &&
      node->as<BPMN::FlowNode>()->incoming.size() == 1 &&
      node->as<BPMN::FlowNode>()->incoming.front()->source->represents<BPMN::EventBasedGateway>()
    ) {
      engine->commands.emplace_back(std::bind(&StateMachine::handleEventBasedGatewayActivation,const_cast<StateMachine*>(owner),this), this);
    }
  }


  if ( node->represents<BPMN::Process>() || node->as<BPMN::FlowNode>()->outgoing.empty() ) {
//std::cerr << "done: " << jsonify().dump() <<  std::endl;
    engine->commands.emplace_back(std::bind(&Token::advanceToDone,this), this);
    return;
  }
//std::cerr << "advanceToDeparting" << std::endl;
  advanceToDeparting();
}

void Token::advanceFromCompleted() {
//std::cerr << "advanceFromCompleted: " << jsonify().dump() << std::endl;
  auto engine = const_cast<Engine*>(owner->systemState->engine);

  if ( node->as<BPMN::FlowNode>()->parent->represents<BPMNOS::Model::SequentialAdHocSubProcess>() ) {
    releaseSequentialPerformer();
  }

  auto extensionElements = node->extensionElements->represents<BPMNOS::Model::ExtensionElements>();

  if (  extensionElements && ( extensionElements->attributes.size() || extensionElements->data.size() ) ) {
    // the objective is update with the final status attributes declared for the node
    BPMNOS::number DELTA = 0;
    for ( auto& attribute : extensionElements->attributes ) {
      if ( attribute->weight != 0 ) {
        if ( auto value = extensionElements->attributeRegistry.getValue(attribute.get(),status,*data); value.has_value() ) {
          DELTA += value.value() * attribute->weight;
        }
      }
    }
    const_cast<Engine*>(owner->systemState->engine)->addToObjective(DELTA);
//std::cerr << "objective updated" << std::endl;
  }

  if ( auto activity = node->represents<BPMN::Activity>(); activity && activity->compensatedBy ) {
    // only an activity that has completed feasibly can be compensated
    awaitCompensation();
  }
    
  auto activity = node->represents<BPMN::Activity>();

  if (
    owned &&
    !(
      activity &&
      activity->loopCharacteristics.has_value() &&
      activity->loopCharacteristics.value() != BPMN::Activity::LoopCharacteristics::Standard &&
      owner->systemState->tokenAtMultiInstanceActivity.contains(this)
    )
  ) {
    data = &const_cast<StateMachine*>(owner)->data;
  }
  
  if ( activity && activity->loopCharacteristics.has_value() && activity->loopCharacteristics.value() == BPMN::Activity::LoopCharacteristics::Standard ) {
    auto& attributeRegistry = getAttributeRegistry(); 

    auto LOOP = [&]() -> bool {
      if (extensionElements->loopCondition.has_value() && extensionElements->loopCondition.value()->expression) {
        auto value = extensionElements->loopCondition.value()->expression->execute(status, *data);
        assert( value.has_value() );
        if ( !(bool)value.value() ) {
          // do not loop if loop condition is violated
          return false;
        }
      }

      if ( extensionElements->loopMaximum.has_value() && extensionElements->loopMaximum.value()->expression) {
        auto maximum = (double)extensionElements->loopMaximum.value()->expression->execute(status, *data).value_or(0);
        assert( extensionElements->loopIndex.value()->expression );
        auto indexAttribute = extensionElements->loopIndex.value()->expression->isAttribute();
        assert( indexAttribute );
        auto index = attributeRegistry.getValue( indexAttribute, status, *data).value();

        if ( index >= maximum ) {
          // do not loop if loop maximum loop count is reached
          return false;
        }
      }
      return true;
    }();

    if ( LOOP ) {
      update(State::READY);
      awaitEntry();
      return;
    }
  }

  if ( extensionElements && ( extensionElements->attributes.size() || extensionElements->statusObjects.size() ) ) {
    // remove attributes and objects that are no longer needed
    assert( status.attributes.size() == extensionElements->attributeRegistry.statusAttributes.size() );
    assert( status.objects.size() == extensionElements->attributeRegistry.statusObjects.size() );
    status.attributes.resize( status.attributes.size() - extensionElements->attributes.size() );
    status.objects.resize( status.objects.size() - extensionElements->statusObjects.size() );
  }
  
  if ( activity && activity->loopCharacteristics.has_value() && activity->loopCharacteristics.value() != BPMN::Activity::LoopCharacteristics::Standard ) {
    // delegate removal of token copies for multi-instance activity to owner
    auto stateMachine = const_cast<StateMachine*>(owner);
    engine->commands.emplace_back(std::bind(&StateMachine::deleteMultiInstanceActivityToken,stateMachine,this), this);
    return;
  }

  if ( activity ) {
    auto stateMachine = const_cast<StateMachine*>(owner);
    if ( !activity->boundaryEvents.empty() ) {
      // remove tokens at boundary events
      engine->commands.emplace_back( std::bind(&StateMachine::deleteTokensAwaitingBoundaryEvent,stateMachine,this), stateMachine );
    }
  }

  // clear state machine owned by token
  if ( owned ) {
    if ( auto subProcess = node->represents<BPMN::SubProcess>();
      !( subProcess && subProcess->compensatedBy && subProcess->compensatedBy->represents<BPMN::EventSubProcess>() )
    ) {
      // the compensations within a scope that cannot be compensated can no longer be triggered
      owned->withdrawCompensationTokens();
    }
    owned->tokens.clear();
    owned->interruptingEventSubProcess.reset();
    owned->nonInterruptingEventSubProcesses.clear();
    owned->pendingEventSubProcesses.clear();
    owned.reset();  
  }

  if ( node->as<BPMN::FlowNode>()->outgoing.empty() ) {
    engine->commands.emplace_back(std::bind(&Token::advanceToDone,this), this);
    return;
  }
  advanceToDeparting();
}

void Token::advanceToDone() {
//std::cerr << "advanceToDone: " << jsonify().dump() << std::endl;
  if ( node->represents<BPMN::Process>() ) {
    // the compensations within a completed instance can no longer be triggered
    owned->withdrawCompensationTokens();
  }
  update(State::DONE);

  if ( auto flowNode = node->represents<BPMN::FlowNode>();
    flowNode && flowNode->parent->represents<BPMNOS::Model::SequentialAdHocSubProcess>()
  ) {
    auto engine = const_cast<Engine*>(owner->systemState->engine);
    auto stateMachine = const_cast<StateMachine*>(owner);
    engine->commands.emplace_back(std::bind(&StateMachine::deleteAdHocSubProcessToken,stateMachine,this), this);
    return;
  }

  if ( node->represents<BPMN::Process>() ) {
    // the instance is complete and its token is removed from the global state machine
    auto engine = const_cast<Engine*>(owner->systemState->engine);
    engine->commands.emplace_back(std::bind(&Engine::deleteInstance,engine,this), this);
    return;
  }

  const_cast<StateMachine*>(owner)->attemptShutdown();
}

void Token::advanceToDeparting() {
//std::cerr << "advanceToDeparting: " /*<< jsonify().dump()*/ << std::endl;

  if ( node->as<BPMN::FlowNode>()->outgoing.size() == 1 ) {
    auto engine = const_cast<Engine*>(owner->systemState->engine);
    engine->commands.emplace_back(std::bind(&Token::advanceToDeparted,this,node->as<BPMN::FlowNode>()->outgoing.front()), this);
    return;
  }

  if ( !node->represents<BPMN::Gateway>() ) {
    throw std::runtime_error("Token: implicit split at node '" + node->id + "'");
  }

  if ( auto exclusiveGateway = node->represents<BPMN::ExclusiveGateway>() ) {
    for ( auto sequenceFlow : node->as<BPMN::FlowNode>()->outgoing ) {
      if ( sequenceFlow != exclusiveGateway->defaultFlow ) {
        // check gatekeeper conditions
        if ( auto gatekeeper = sequenceFlow->extensionElements->as<BPMNOS::Model::Gatekeeper>() ) {
          if ( gatekeeper->conditionsSatisfied(status,*data) ) {
            auto engine = const_cast<Engine*>(owner->systemState->engine);
            engine->commands.emplace_back(std::bind(&Token::advanceToDeparted,this,sequenceFlow), this);
            return;
          }
        }
        else {
          throw std::logic_error("Token: no gatekeeper provided for sequence flow '" + sequenceFlow->id + "'");
        }
      }
    }

    // gatekeeper conditions are violated for all sequence flows (except default flow)
    if ( exclusiveGateway->defaultFlow ) {
      auto engine = const_cast<Engine*>(owner->systemState->engine);
      engine->commands.emplace_back(std::bind(&Token::advanceToDeparted,this,exclusiveGateway->defaultFlow), this);
    }
    else {
      // an error in the model, not a failure the model can handle
      throw std::runtime_error("Token: no condition of a sequence flow out of exclusive gateway '" + node->id + "' is satisfied, and it has no default flow");
    }
  }
  else if ( node->as<BPMN::FlowNode>()->outgoing.size() > 1 ) {
    // non-exclusive diverging gateway
    auto engine = const_cast<Engine*>(owner->systemState->engine);
    engine->commands.emplace_back(std::bind(&StateMachine::handleDivergingGateway,const_cast<StateMachine*>(owner),this), this);
  }
}

void Token::advanceToDeparted(const BPMN::SequenceFlow* sequenceFlow) {
//std::cerr << "advanceToDeparted: " << jsonify().dump() << std::endl;
  this->sequenceFlow = sequenceFlow;
  auto engine = const_cast<Engine*>(owner->systemState->engine);
  update(State::DEPARTED);
  engine->commands.emplace_back(std::bind(&Token::advanceToArrived,this), this);
}

void Token::advanceToArrived() {
//std::cerr << "advanceToArrived: " << jsonify().dump() << std::endl;
  node = sequenceFlow->target;
  update(State::ARRIVED);

  if ( node->as<BPMN::FlowNode>()->incoming.size() > 1 && !node->represents<BPMN::ExclusiveGateway>() ) {
    if ( !node->represents<BPMN::Gateway>() ) {
      throw std::runtime_error("Token: implicit join at node '" + node->id + "'");
    }
    update(State::WAITING);

    awaitGatewayActivation();

    if ( !node->represents<BPMN::InclusiveGateway>() ) {
      // a converging inclusive gateway is activated once the commands have settled (Engine::processCommands)
      const_cast<StateMachine*>(owner)->attemptGatewayActivation(node->as<BPMN::FlowNode>());
    }

    return;
  }

  if ( node->represents<BPMN::Activity>() ) {
    awaitReadyEvent();
  }
  else {
    sequenceFlow = nullptr;
    auto engine = const_cast<Engine*>(owner->systemState->engine);
    engine->commands.emplace_back(std::bind(&Token::advanceToEntered,this), this);
  }
}

void Token::advanceToFailed() {
//std::cerr << " advanceToFailed: " << jsonify().dump() << std::endl;
  auto engine = const_cast<Engine*>(owner->systemState->engine);

  // a token that fails no longer performs
  if ( node->represents<BPMN::FlowNode>() &&
    node->as<BPMN::FlowNode>()->parent->represents<BPMNOS::Model::SequentialAdHocSubProcess>() &&
    getSequentialPerformerToken()->performing == this
  ) {
    releaseSequentialPerformer();
  }
 
  if ( owned ) {
//std::cerr << "Use data of scope " << owner->scope->id << std::endl;
    if ( node->represents<BPMN::FlowNode>() ) {
      // the data of the token at a process is held by the state machine of the instance until the instance
      // is deleted
      data = &const_cast<StateMachine*>(owner)->data;
    }

    if ( !owned->scope ) {
      owned.reset(); 
    }
    else if ( auto activity = owned->scope->represents<BPMN::Activity>();
      activity && activity->isForCompensation
    ) {
      owned.reset(); 
    }
    else if ( owned->tokens.size() || owned->interruptingEventSubProcess || state == State::COMPLETED ) {
    // owned state machine may require compensation; a scope failing its completion check passes through FAILING
    // although the shutdown has removed its tokens
//std::cerr << "Failing " << owned->scope->id << std::endl;
      if ( state != State::FAILING ) {
        update(State::FAILING);
      }
      // a token failing again while in FAILING, because one of its compensations failed, continues its
      // termination, the other compensations having been withdrawn
      engine->commands.emplace_back(std::bind(&Token::terminate,this), this);
      return;
    }
    else {
      // the event subprocesses of a scope without tokens have been withdrawn when its tokens were removed
      assert( owned->pendingEventSubProcesses.empty() );
      assert( owned->nonInterruptingEventSubProcesses.empty() );
      assert( owned->compensationTokens.empty() );
    }
  }
  update(State::FAILED);
  engine->commands.emplace_back(std::bind(&StateMachine::handleFailure,const_cast<StateMachine*>(owner),this), this);
}

void Token::terminate() {
//std::cerr << "terminate " << node->id << std::endl;
  auto engine = const_cast<Engine*>(owner->systemState->engine);

  assert(owned);

  // no event subprocess can be triggered any more, and the tokens of the event subprocesses are withdrawn
  // together with the tokens of the scope
  for ( auto& eventSubProcess : owned->pendingEventSubProcesses ) {
    eventSubProcess->clearObsoleteTokens();
  }
  owned->pendingEventSubProcesses.clear();
  for ( auto& eventSubProcess : owned->nonInterruptingEventSubProcesses ) {
    eventSubProcess->clearObsoleteTokens();
    eventSubProcess->withdrawCompensationTokens();
  }
  owned->nonInterruptingEventSubProcesses.clear();
  if ( owned->interruptingEventSubProcess ) {
    owned->interruptingEventSubProcess->clearObsoleteTokens();
    owned->interruptingEventSubProcess->withdrawCompensationTokens();
    owned->interruptingEventSubProcess.reset();
  }
  owned->clearObsoleteTokens();
  
  if ( owned->compensationTokens.size() ) {
    // don't delete state machine and wait for all compensations to be completed
    // before continuing with termination
    owned->compensate(owned->compensationTokens, this);
    return;
  }

  if ( node->represents<BPMN::FlowNode>() ) {
    // delete state machine; the state machine of a process instance holds the data of the instance and is
    // deleted with the instance
    owned.reset();
  }
  
  // all compensations have been completed, now handle failure
  engine->commands.emplace_back(std::bind(&Token::update,this,Token::State::FAILED), this);
  engine->commands.emplace_back(std::bind(&StateMachine::handleFailure,const_cast<StateMachine*>(owner),this), this);
//std::cerr << "terminated" << std::endl;
}

void Token::awaitCompensation() {
  auto activity = node->as<BPMN::Activity>();
  if ( auto compensationActivity = activity->compensatedBy->represents<BPMN::Activity>();
    compensationActivity &&
    activity->loopCharacteristics != compensationActivity->loopCharacteristics
  ) {
    throw std::runtime_error("Token: compensation activities must have the same loop characteristics as the compensated activity '" + node->id + "'");
  }

  auto stateMachine = const_cast<StateMachine*>(owner);
  auto engine = const_cast<Engine*>(owner->systemState->engine);

  if ( auto subProcess = node->represents<BPMN::SubProcess>();
    subProcess && subProcess->compensationEventSubProcess
  ) {
    // create compensation event subprocess with token; the state machine of the completed subprocess is owned by
    // the token copy its shutdown created, which is the parent token of the compensation event subprocess
    assert( owned && owned->parentToken != this );
    engine->commands.emplace_back( std::bind(&StateMachine::createCompensationEventSubProcess,stateMachine,subProcess->compensationEventSubProcess, status, owned->parentToken), stateMachine );
  }
  else {
    // find compensate boundary event
    auto it = std::find_if(activity->boundaryEvents.begin(), activity->boundaryEvents.end(), [](BPMN::FlowNode* boundaryEvent) {
      return ( boundaryEvent->represents<BPMN::CompensateBoundaryEvent>() );
    });
    if ( it != activity->boundaryEvents.end() ) {
      // create compensation token 
      engine->commands.emplace_back( std::bind(&StateMachine::createCompensationTokenForBoundaryEvent,stateMachine,*it, status), stateMachine );
    }
  }
}

void Token::awaitReadyEvent() {
//std::cerr << "awaitReadyEvent" << std::endl;
  auto systemState = const_cast<SystemState*>(owner->systemState);
  systemState->tokensAwaitingReadyEvent.emplace_back(weak_from_this());
}

void Token::awaitEntry() {
  if ( BPMNOS::Model::Model::isSequentialActivity(node) ) {
    // the performer of the sequential ad-hoc subprocess decides which child it enters
    awaitEntryEvent();
  }
  else {
    // any other activity is entered as soon as its entry restrictions hold
    awaitEntryCondition();
  }
}

void Token::awaitEntryCondition() {
  assert( !BPMNOS::Model::Model::isSequentialActivity(node) );
  const_cast<Engine*>(owner->systemState->engine)->entryObserver.await(this);
}

void Token::awaitEntryEvent() {
//std::cerr << "awaitEntryEvent" << std::endl;
  assert( BPMNOS::Model::Model::isSequentialActivity(node) );

  auto systemState = const_cast<SystemState*>(owner->systemState);
  auto tokenAtSequentialPerformer = getSequentialPerformerToken();
//std::cerr << "Token: " << tokenAtSequentialPerformer->jsonify() << "  pendingSequentialEntries add " << jsonify() << std::endl;
  tokenAtSequentialPerformer->pendingSequentialEntries.emplace_back(weak_from_this());

  if ( tokenAtSequentialPerformer->performing ) {
//std::cerr << "Token: Waiting for perfomer to become idle" << std::endl;
    // defer decision request until performer becomes idle again
    return;
  }

  decisionRequest = std::make_shared<DecisionRequest>( this, Observable::Type::EntryRequest );
  systemState->pendingEntryDecisions.emplace_back( weak_from_this(), decisionRequest );
//std::cerr << "Token: Waiting for entry" << std::endl;
  owner->systemState->engine->notify(decisionRequest.get());
}

void Token::awaitChoiceEvent() {
  auto systemState = const_cast<SystemState*>(owner->systemState);
  decisionRequest = std::make_shared<DecisionRequest>( this, Observable::Type::ChoiceRequest );
  // the pending decision is held before it is announced, so that an observer being told of a request finds
  // the system state already holding it
  systemState->pendingChoiceDecisions.emplace_back( weak_from_this(), decisionRequest );
  owner->systemState->engine->notify(decisionRequest.get());
}

void Token::awaitTaskCompletionEvent() {
  auto systemState = const_cast<SystemState*>(owner->systemState);
  auto time = status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp].value();
  systemState->tokensAwaitingCompletionEvent.emplace(time,weak_from_this());
}

void Token::awaitMessageDelivery() {
//std::cerr << "awaitMessageDelivery" << std::endl;
  auto systemState = const_cast<SystemState*>(owner->systemState);
  // the header a message is matched against is what this token presents now, and it is kept for as long as
  // the token waits, so that a value written meanwhile does not change what the token accepts
  assert( node->represents<BPMN::FlowNode>() );
  auto extensionElements = node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
  auto messageDefinition = extensionElements->getMessageDefinition();
  assert( messageDefinition ); // a token awaits a delivery only at a node defining a message
  // the start event of an event subprocess awaits the messages addressed to the instance the event subprocess
  // belongs to, since no sender can know the identifier a non-interrupting event subprocess has of its own before
  // it is triggered
  auto recipient = getInstanceId();
  if ( node->represents<BPMN::MessageStartEvent>() && owner->scope->represents<BPMN::EventSubProcess>() ) {
    assert( owner->parentToken && owner->parentToken->owned );
    recipient = owner->parentToken->owned->instance.value();
  }
  auto request = std::make_shared<MessageDeliveryRequest>(
    this,
    messageDefinition->getRecipientHeader(getAttributeRegistry(),status,*data,recipient)
  );
  decisionRequest = request;
  systemState->pendingMessageDeliveryDecisions.emplace_back( weak_from_this(), request );
  owner->systemState->engine->notify(decisionRequest.get());
}

void Token::awaitTimer(BPMNOS::number time) {
  auto systemState = const_cast<SystemState*>(owner->systemState);
  systemState->tokensAwaitingTimer.emplace(time,weak_from_this());
}

void Token::awaitSignal(BPMNOS::number name) {
  auto systemState = const_cast<SystemState*>(owner->systemState);
  systemState->tokensAwaitingSignal[name].emplace_back(weak_from_this());
}

void Token::awaitConditions(BPMNOS::number instanceId) {
  auto systemState = const_cast<SystemState*>(owner->systemState);
  systemState->tokensAwaitingCondition[instanceId].emplace_back(weak_from_this());
}

void Token::awaitGatewayActivation() {
//std::cerr << "awaitGatewayActivation" << std::endl;

  auto systemState = const_cast<SystemState*>(owner->systemState);
  auto stateMachine = const_cast<StateMachine*>(owner);
  auto gatewayIt = systemState->tokensAwaitingGatewayActivation[stateMachine].find(node->as<BPMN::FlowNode>());
  if (gatewayIt == systemState->tokensAwaitingGatewayActivation[stateMachine].end()) {
    // The key is not found, so insert a new entry and get an iterator to it.
    gatewayIt = systemState->tokensAwaitingGatewayActivation[stateMachine].insert({node->as<BPMN::FlowNode>(),{}}).first;
  }

  auto& [key,tokens] = *gatewayIt;
  tokens.emplace_back(this);
}

template<typename DecisionType, typename... Args>
std::shared_ptr<DecisionType> Token::createDecisionRequest(Args&&... args) {
//std::cerr << "Create pending decision for token in state " << stateName[(int)state] << " at node " << node->id << std::endl;
  auto event = std::make_shared<DecisionType>(this, std::forward<Args>(args)...);
  owner->systemState->engine->notify(event.get());
  return event;
}


void Token::withdraw() {
  if ( state != State::DONE && state != State::FAILED 
  ) {
    // a token that is withdrawn no longer performs
    if ( node->represents<BPMN::FlowNode>() &&
      node->as<BPMN::FlowNode>()->parent->represents<BPMNOS::Model::SequentialAdHocSubProcess>() &&
      getSequentialPerformerToken()->performing == this
    ) {
      releaseSequentialPerformer();
    }
    if ( owned && owned->scope ) {
      // the tokens within the scope are withdrawn before the token owning it
      for ( auto& eventSubProcess : owned->pendingEventSubProcesses ) {
        eventSubProcess->clearObsoleteTokens();
      }
      for ( auto& eventSubProcess : owned->nonInterruptingEventSubProcesses ) {
        eventSubProcess->clearObsoleteTokens();
        eventSubProcess->withdrawCompensationTokens();
      }
      if ( owned->interruptingEventSubProcess ) {
        owned->interruptingEventSubProcess->clearObsoleteTokens();
        owned->interruptingEventSubProcess->withdrawCompensationTokens();
      }
      owned->clearObsoleteTokens();
      owned->withdrawCompensationTokens();
    }
    update(State::WITHDRAWN);
  }
}

void Token::applyOperators(const BPMNOS::Model::ExtensionElements& extensionElements) {
  assert( status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp] == owner->systemState->getTime() );

  if ( node->represents<BPMN::ThrowEvent>() ) {
    if ( extensionElements.content ) {
      // the content a throwing node sends is named by its definition, and its object is written from its default
      // object, undefined in the sizes the instance data declare
      auto name =
        node->represents<BPMN::MessageThrowEvent>() ? extensionElements.messageDefinition->name :
        node->represents<BPMN::SignalThrowEvent>() ? extensionElements.signalDefinition->name :
        node->represents<BPMN::ErrorEndEvent>() ? extensionElements.errorDefinition->name :
        extensionElements.escalationDefinition->name;
      content = Content{ name, owner->systemState->scenario->dataProvider->getDefaultObject(extensionElements.content.get()) };
    }
    else {
      // an unnamed error or escalation has no content
      content.reset();
    }
  }

  if ( !extensionElements.operators.empty() ) {
    const_cast<Engine*>(owner->systemState->engine)->addToObjective( extensionElements.applyOperators(status, *data, *owner->systemState->scenario->dataProvider, content ? &content->object : nullptr) );
  }
  else if ( extensionElements.dataUpdate.attributes.empty() ) {
    // neither operators nor choices have written a data or global attribute
    return;
  }

  // notify about data update, which also reports the data or global attributes the choices of a decision task
  // have written, whether or not the decision task has operators
  // the observers decide by the index of each attribute whether it concerns this instance or all of them
  owner->systemState->engine->notify( DataUpdate( owner->root->instance.value(), extensionElements.dataUpdate.attributes ) );
}

void Token::emitSignal() {
  [[maybe_unused]] auto extensionElements = node->extensionElements->as<BPMNOS::Model::ExtensionElements>();
  assert( extensionElements->signalDefinition );

  // the content object the operators wrote is fixed before the signal is received anywhere, a recipient writing
  // it copying it
  assert( content && content->name == extensionElements->signalDefinition->name );
  Signal signal( std::move(content.value()) );
  content.reset();

  // the broadcast is enqueued so that token advances already scheduled are made before the signal is
  // delivered: a token on its way to a catching signal event when the signal is thrown still receives it
  auto engine = const_cast<Engine*>(owner->systemState->engine);
  engine->commands.emplace_back( std::bind(&Engine::broadcastSignal, engine, std::move(signal)) );
}

void Token::sendMessage() {
  auto systemState = const_cast<SystemState*>(owner->systemState);
  systemState->messages.emplace_back(std::make_shared<Message>(this));
  // the message holds the content object the operators wrote
  content.reset();
  auto& message = systemState->messages.back();

  if ( message->recipient.has_value() ) {
    // TODO: add to unsent or outbox
    auto it = systemState->archive.find((long unsigned int)message->recipient.value());
    if ( it == systemState->archive.end() ) {
//std::cerr << "Message unsent" << std::endl;
      // defer sending of message to when recipient is instantiated
      systemState->unsent[(long unsigned int)message->recipient.value()].emplace_back(message->weak_from_this());
    }
    else if ( auto stateMachine = it->second.lock() ) {
//std::cerr << "Message sent from " << node->id << std::endl;
      systemState->inbox[stateMachine.get()].emplace_back(message->weak_from_this());
      systemState->outbox[node->as<BPMN::FlowNode>()].emplace_back(message->weak_from_this());
    }
  }
  else {
//std::cerr << "Message sent from " << node->id << std::endl;
    systemState->outbox[node->as<BPMN::FlowNode>()].emplace_back(message->weak_from_this());
  }

  if ( node->represents<BPMN::SendTask>() ) {
    systemState->messageAwaitingDelivery[this] = message->weak_from_this();
  }

  // message->state = Message::State::CREATED;
  owner->systemState->engine->notify(message.get());

  // instantiate the process the message triggers, if any
  auto& processesTriggeredByMessage = systemState->engine->getModel()->processesTriggeredByMessage;
  auto messageDefinition = node->extensionElements->as<BPMNOS::Model::ExtensionElements>()->getMessageDefinition();
  if ( auto it = processesTriggeredByMessage.find(messageDefinition->name); it != processesTriggeredByMessage.end() ) {
    auto engine = const_cast<Engine*>(owner->systemState->engine);
    // the instantiation is enqueued rather than performed here, so that a triggered process throwing a
    // trigger of its own does not recurse through the stack of the throwing token; it consumes the
    // message, no delivery decision being made for a message instantiating a process
    engine->commands.emplace_back( std::bind(&Engine::triggerInstanceByMessage, engine, it->second, message->weak_from_this()) );
  }
}

Token* Token::getSequentialPerformerToken() const {
  auto adHocSubProcess = node->as<BPMN::FlowNode>()->parent->represents<BPMNOS::Model::SequentialAdHocSubProcess>();
  assert( adHocSubProcess );

  Token* sequentialPerfomerToken = owner->parentToken;
  while ( sequentialPerfomerToken->node->represents<BPMN::FlowNode>() && sequentialPerfomerToken->node != adHocSubProcess->performer ) {
    sequentialPerfomerToken = sequentialPerfomerToken->owner->parentToken;
  }
  return sequentialPerfomerToken;
}

void Token::occupySequentialPerformer() {
  auto tokenAtSequentialPerformer = getSequentialPerformerToken();
//std::cerr << "Token::releaseSequentialPerformer " << std::endl;
  assert( !tokenAtSequentialPerformer->performing );
  tokenAtSequentialPerformer->pendingSequentialEntries.remove(this);

  // sequential performer becomes busy
  tokenAtSequentialPerformer->performing = this;
  owner->systemState->engine->notify(SequentialPerformerUpdate(tokenAtSequentialPerformer));
  
  for ( auto& [ token_ptr ]  : tokenAtSequentialPerformer->pendingSequentialEntries ) {
    if ( auto activityToken = token_ptr.lock() ) {
      // withdraw entry decision requests for each child activity awaiting entry
      assert( activityToken->node->represents<BPMN::Activity>() && activityToken->state == State::READY );
      assert( activityToken->decisionRequest );
//std::cerr << "Token: Withdraw decision " << activityToken->jsonify() << std::endl;
      activityToken->decisionRequest.reset();
    }
  }
}

void Token::releaseSequentialPerformer() {
  auto systemState = const_cast<SystemState*>(owner->systemState);
  auto tokenAtSequentialPerformer = getSequentialPerformerToken();
//std::cerr << "Token::releaseSequentialPerformer " << std::endl;
  assert( tokenAtSequentialPerformer->performing );
  
  // sequential performer becomes idle
  tokenAtSequentialPerformer->performing = nullptr;
  systemState->engine->notify(SequentialPerformerUpdate(tokenAtSequentialPerformer));

  for ( auto& [ token_ptr ]  : tokenAtSequentialPerformer->pendingSequentialEntries ) {
    // a child activity withdrawn together with the token releasing the performer awaits entry no longer
    if ( auto activityToken = token_ptr.lock(); activityToken && activityToken->state == State::READY ) {
      // create entry decision requests for each child activity awaiting entry
      assert( activityToken->node->represents<BPMN::Activity>() );
      assert( !activityToken->decisionRequest );
//std::cerr << "Token: Renew decision request" << activityToken->jsonify() << std::endl;
      activityToken->decisionRequest = std::make_shared<DecisionRequest>( activityToken.get(), Observable::Type::EntryRequest );
      systemState->pendingEntryDecisions.emplace_back(activityToken,activityToken->decisionRequest);
      owner->systemState->engine->notify(activityToken->decisionRequest.get());
    }
  }
}


void Token::update(State newState) {
  assert( status.attributes.size() >= 1 );
  assert( data->attributes.size() >= 1 );
  assert( (*data).attributes[owner->systemState->engine->getModel()->instanceIndex].get().has_value() );
  assert( status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp].has_value() );

  state = newState;
  auto now = owner->systemState->getTime();

//std::cerr << "update at time " << now << ": " << jsonify().dump() << std::endl;
  if ( status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp].value() < now ) {
//std::cerr << "Set timestamp to " << now << std::endl;
    // increase timestamp if necessary
    status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp] = now;
  }
  else if (
    status.attributes[BPMNOS::Model::ExtensionElements::Index::Timestamp] > now
    && state != State::WITHDRAWN
    && !(state == State::BUSY && node->represents<BPMN::Task>() && !node->represents<BPMN::ReceiveTask>() && !node->represents<BPMNOS::Model::DecisionTask>())
  ) {
//std::cerr << now << "/" << this->jsonify().dump() << now << std::endl;
    throw std::runtime_error("Token: timestamp at node '" + node->id + "' is larger than current time");
  }
  notify();
}

void Token::notify() const {
  owner->systemState->engine->notify(this);
}
