# Controller
@page controller Controller

A @ref BPMNOS::Execution::Controller "controller" is responsible for making @ref BPMNOS::Execution::Decision "decisions", i.e.,
- @ref BPMNOS::Execution::EntryDecision "entry decisions",
- @ref BPMNOS::Execution::ChoiceDecision "choice decisions",
- @ref BPMNOS::Execution::MessageDeliveryDecision "message delivery decisions", and
- @ref BPMNOS::Execution::DeferralDecision "deferral decisions"

during process execution.

A controller has to @ref BPMNOS::Execution::Controller::connect "connect" to an @ref BPMNOS::Execution::Engine "execution engine" to be informed about relevant changes in the @ref BPMNOS::Execution::SystemState "system state", i.e., about
- @ref BPMNOS::Execution::DecisionRequest "requests for a decision" to
  - @ref BPMNOS::Execution::Observable::Type::EntryRequest  "enter a node",
  - @ref BPMNOS::Execution::Observable::Type::ChoiceRequest "make a choice", or to
  - @ref BPMNOS::Execution::Observable::Type::MessageDeliveryRequest"deliver a message",
- @ref BPMNOS::Execution::DataUpdate "updates of data attribute values or global attribute values", the update of the global attribute `time` at every clock tick included,
- @ref BPMNOS::Execution::SequentialPerformerUpdate "sequential performers becoming busy or idle", and
- @ref BPMNOS::Execution::Message "messages sent".

Moreover, by connecting to the execution engine, the engine is enabled to @ref BPMNOS::Execution::EventListener::fetchEvent "fetch events" which are @ref BPMNOS::Execution::EventDispatcher::dispatchEvent "dispatched" by the controller.

## Greedy controller

A controller takes only decisions: the entries of children of sequential ad-hoc subprocesses, the choices at decision tasks, and the deliveries of messages that are not directly addressed. The engine itself enters any other activity as soon as its entry restrictions hold, through its @ref BPMNOS::Execution::EntryObserver "entry observer", and delivers a message whose sender explicitly addresses its recipient or whose recipient explicitly refers to its sender, through its @ref BPMNOS::Execution::DirectMessageObserver "direct message observer", consulting both before the controller. Neither is a decision, so that a controller receives no entry request of an activity outside a sequential ad-hoc subprocess. The @ref BPMNOS::Execution::InstantEntry "instant entry dispatcher", which enters the first child awaiting entry without checking feasibility, is available as a policy for these entries.

The @ref BPMNOS::Execution::GreedyController "greedy controller" is a @ref BPMNOS::Execution::Controller "controller" that holds one dispatcher for each kind of decision, each walking a collection of candidates in the order of their rewards:

- the @ref BPMNOS::Execution::Choices "choices" evaluate the alternatives of every pending choice request. A choice allowing at least `config.bisect` values is searched by bisection and every other choice is enumerated; if `config.bisect` is not set, every choice with a step is enumerated and a choice of a decimal attribute without a step is searched by bisection. Every evaluated alternative is a candidate,
- the @ref BPMNOS::Execution::SequentialEntries "sequential entries" evaluate the entry decisions for activities within sequential ad-hoc subprocesses,
- the @ref BPMNOS::Execution::MessageDeliveries "message deliveries" evaluate the message delivery decisions.

Each dispatcher yields the best feasible decision of its collection, or the deferral of one of its decision points if deferring is valued higher, and the controller dispatches the decision of the highest reward among them, which is the best feasible decision of all, a tie going to the dispatcher listed first, in the order above. No kind of decision takes precedence over another, so that a choice competes with the entries and the deliveries. The collections cache their evaluations and evaluate a decision anew only when a data update touches an attribute it depends on. The alternatives of a choice request are invalidated as a whole: when one of them is invalidated, every alternative of the request is dropped and its search is run again, since the values a choice allows are read from the data and the alternatives a bisection evaluates depend on the rewards it finds.

All evaluations are conducted by an @ref BPMNOS::Execution::Evaluator "evaluator".

## Deferrals

A @ref BPMNOS::Execution::DeferralDecision "deferral decision" is the decision not to act for a token until its decision situation has changed. It is possible for a decision point for which the model states a deferral, as described for the extension elements, and is evaluated, ranked, dispatched, announced and logged as any other decision, but changes nothing in the system state. A decision point is represented by its token: the performer token for the entries of the sequential activities of a performer, the token at a catch event for the delivery of a message, and the token at a decision task for its choice. A token awaiting entry at a sequential activity represents the decision point of its performer, and any other token its own.

Each greedy dispatcher holds the @ref BPMNOS::Execution::Deferrals "deferrals" of its kind of decision, which @ref BPMNOS::Execution::Deferrals::createDecision "create" the deferral decision for a request. There is none if the model states no deferral, if its condition does not hold on the token of the decision point, or if it is not admissible: a deferral is admissible if it depends on time, if the system state awaits an event, or if the data provider of the scenario expects data, since otherwise no reconsideration could come. The dispatcher considers the deferral of a decision point only if it has a feasible candidate there, and dispatches it if its value is higher than the reward of the best candidate, a tie going to acting. The controller compares the decisions of its dispatchers by their rewards and does not distinguish deferrals from other decisions.

The deferrals observe the decisions announced by the engine and defer the decision point of an announced deferral decision of their kind together with its pending requests, for a performer the entry requests of every token awaiting entry at it. A deferral ends at its first reconsideration, which reaches the deferrals as a notification: a request arriving at the decision point, a message created which may be delivered to a deferred catch event, a data update naming one of its observed attributes, a data update touching an attribute its condition reads after which the condition no longer holds, and a clock tick at which it is no longer admissible. A data update concerns the deferrals of the instance that wrote it, and every deferral if a global attribute is written. A deferral whose requests have all expired, the decision having been taken by another decision maker or the token having been withdrawn, withholds nothing and is removed when next met. An installed system state ends every deferral, since none of the deferred tokens exists in it.

The deferrals are read by the collection of candidates constructed with them. The collection leaves the decisions of a deferred token unevaluated, so that they are evaluated in the first round after the deferral ends, and passes over the candidates of deferred tokens when iterated. A collection constructed without deferrals behaves as if nothing is deferred.

## Playback controller

The @ref BPMNOS::Execution::PlaybackController "playback controller" plays back the decisions of a log. The log is the JSON output of the engine, an array of records each tagged by its kind, as `bpmnos-greedy` writes it with `--json`, of which the controller reads the clock ticks and the decisions and ignores every other record. A decision is a record tagged `event` whose object states its kind by the key `decision`:

- `{"event": {"decision": "entry", "processId", "instanceId", "nodeId"}}` is the entry of a child of a sequential ad-hoc subprocess by the token of the instance at the node,
- `{"event": {"decision": "choice", "processId", "instanceId", "nodeId", "choices"}}` states the values chosen at a decision task by attribute name,
- `{"event": {"decision": "messagedelivery", "processId", "instanceId", "nodeId", "message"}}` is the delivery of the message whose origin and, if stated in its header, sender are given, and
- `{"event": {"decision": "deferral", "processId", "instanceId", "nodeId"}}` is the deferral of the decision point represented by the token of the instance at the node, for a performer the node declaring it.

The reward a recorded decision carries is not read. A decision belongs to the time of the last clock tick `{"event": {"event": "clocktick", "time"}}` before it, and a decision before the first clock tick to the time the run starts. Since the engine carries out everything that is not a decision itself, a log recorded by the engine and a log stating its decisions alone are played back alike.

A decision is dispatched when its request is pending. The engine advances time one clock tick at a time from the start of the run, and a decision with a time is scheduled at the time the run reaches that is nearest to its own, so that a time a solver states inexactly, slightly above or below a time the run reaches, is that time. A decision whose time lies before the start of the run, and a decision without a time, stated before the first clock tick, are scheduled at the start of the run, so that a log without clock ticks states only the order of the decisions. A decision is due once the run has reached the time it is scheduled at. At every fetch, the controller dispatches the first due decision, in the order of time and within it of the log, whose request is pending. A decision dispatched later than the time it is scheduled at is reported as a deviation, the time the log states being reported with it. A decision whose request never becomes pending is not dispatched, so that the run continues until it ends otherwise, at the latest at its end time, and the playback is incomplete. A request is matched by the process, the instance and the node of its token, and a message delivery additionally by a message among the candidates of the request whose origin, header and content agree with those the log states, a value the log leaves undefined agreeing with any. An entry waits while an entry listed before it for the same performer has not been dispatched, so that the entries of every performer keep the order of the log; the performer is the performer node of its sequential ad-hoc subprocess within the instance of the entry, without the event subprocesses and multi-instance activities within the performer by which the instance is disambiguated. Every other decision is dispatched as soon as its request is pending. Before it is dispatched, a decision is evaluated by the evaluator given to the controller, a @ref BPMNOS::Execution::LocalEvaluator "local evaluator" by default, which records its reward in the log of the playback. A decision the evaluator finds infeasible is not dispatched but waits until it becomes feasible, as the decision of any controller has to. Every deferral is infeasible for a local evaluator, so that a log containing deferrals is played back completely only with a @ref BPMNOS::Execution::GuidedEvaluator "guided evaluator".

The playback stops at the first mismatch, by a termination event, since the objective of a run deviating from the log validates nothing. A mismatch is a choice lacking the value of one of the attributes of the decision task, or the entry of an activity outside a sequential ad-hoc subprocess, which is not a decision. The controller reports the number of decisions read and dispatched, the deviations and the mismatch, which `bpmnos-playback` appends to its JSON output as a record tagged `playback`.

A log can be played back exactly for a model whose executions are determined by the times of their decisions, the order of the entries of every performer, the values chosen and the messages delivered, that is for a model with deterministic data, a static or expected-value data provider, whose decisions are identified by process, instance and node, and whose times lie on the clock grid of the engine. Assignment, scheduling and routing problems belong to this class. For such a model, a formulation of its decisions as a mixed-integer program can be checked by playing back a solution: the objective of the playback must equal the objective of the solution, and the first decision that cannot be played back shows where formulation and model disagree.

## Evaluator

The @ref BPMNOS::Execution::Evaluator "evaluator" is responsible for determining whether a decision can be taken without violating any restrictions and to quantify the value of taking the decision.

### Local evaluator
The @ref BPMNOS::Execution::LocalEvaluator "Local evaluator" makes local observations to evaluate a decision. It does not consider guidance, so that every deferral, being stated by a guidance, is infeasible.

### Guided evaluator
The @ref BPMNOS::Execution::GuidedEvaluator "Guided evaluator" makes local observations and includes @ref BPMNOS::Model::Guidance "guidance" provided with the model to evaluate a decision. The attributes a guidance declares take only the values the model assigns to them, by expression or by the operators of the guidance, and a data provider rejects a value given for them in the data. An entry guidance may be given only for a child of a sequential ad-hoc subprocess, whose entry is decided by its performer; any other activity is entered as soon as its restrictions are satisfied, so that the model reader rejects an entry guidance given for it.
