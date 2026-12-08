#include "source/extensions/filters/http/ai_protocol_manager/schema/gemini_interactions.h"

#include "absl/status/status.h"

namespace Envoy {
namespace Extensions {
namespace HttpFilters {
namespace AiProtocolManager {
namespace GeminiInteractions {

// Unlike generateContent, the Interactions API has one spelling per field, in snake case, so
// properties declare no aliases. Optional fields are nullable, as null leaves a field unset.
//
// The parser stores any string longer than the inline threshold (1KiB by default) as an external
// buffer reference, which validation rejects unless the field is marked `.offloadable()`. So is
// every field that carries conversation content.

namespace {

// A field the request sets, to something other than null.
bool isSet(const nlohmann::json& json, absl::string_view key) {
  const auto it = json.find(key);
  return it != json.end() && !it->is_null();
}

// What the API requires that `.required()` cannot say: a target, the model or the agent, and the
// `input`, except in a continuation. A request that continues a long decode carries a
// `continuation_token` and no `input`, as the Gen AI SDK sends it.
absl::Status validateRequiredFields(const nlohmann::json& json) {
  if (!isSet(json, "model") && !isSet(json, "agent")) {
    return absl::InvalidArgumentError("missing required field: model or agent");
  }
  if (!isSet(json, "input") && !isSet(json, "continuation_token")) {
    return absl::InvalidArgumentError("missing required field: input");
  }
  return absl::OkStatus();
}

// A content block: text, image, audio, document or video, as `type` says.
Schema contentSchema() {
  return Schema::object({
      {"type", Schema::string().required()},
      {"text", Schema::string().offloadable().nullable()},
      // Base64 media, routinely megabytes.
      {"data", Schema::string().offloadable().nullable()},
      // Can exceed the inline threshold, e.g. a long pre-signed URL.
      {"uri", Schema::string().offloadable().nullable()},
      {"mime_type", Schema::string().nullable()},
  });
}

// A content block or a step, in one flat object: `input` takes either kind, and each is told
// apart by `type`. Which fields apply depends on `type`, which is not checked: each field is type
// checked when present, and the API rejects bad combinations.
Schema turnSchema() {
  return Schema::object({
      {"type", Schema::string().required()},
      // Content blocks.
      {"text", Schema::string().offloadable().nullable()},
      {"data", Schema::string().offloadable().nullable()},
      {"uri", Schema::string().offloadable().nullable()},
      {"mime_type", Schema::string().nullable()},
      // Steps. `user_input` and `model_output` nest content blocks.
      {"content", Schema::array(contentSchema()).nullable()},
      {"id", Schema::string().nullable()},
      {"call_id", Schema::string().nullable()},
      {"name", Schema::string().nullable()},
      // A function's own arguments, so only that they are an object is checked.
      {"arguments", Schema::object({}).nullable()},
      // Left unchecked: the reference allows a string or a list of content blocks, and the
      // developer guide sends an object.
      {"result", Schema::any()},
      {"is_error", Schema::boolean().nullable()},
      // An opaque signature, with no documented size bound.
      {"signature", Schema::string().offloadable().nullable()},
  });
}

// A tool, told apart by `type`: a function, or a built-in tool such as Google Search.
Schema toolSchema() {
  return Schema::object({
      {"type", Schema::string().required()},
      {"name", Schema::string().nullable()},
      {"description", Schema::string().offloadable().nullable()},
      // A JSON Schema, so its contents are left unchecked.
      {"parameters", Schema::object({}).nullable()},
  });
}

} // namespace

PayloadSchema createPayloadSchema() {
  return PayloadSchema{
      /*request_schema=*/RequestSchema{
          Schema::object({
                             // Kept inline, for the AI filters after this one. One of the two is
                             // required; see validateRequiredFields().
                             {"model", Schema::string().nullable()},
                             {"agent", Schema::string().nullable()},
                             // Required unless the request continues an interaction; see
                             // validateRequiredFields().
                             {"input", Schema::oneOf({
                                                         Schema::string().offloadable(),
                                                         turnSchema(),
                                                         Schema::array(turnSchema()),
                                                     })
                                           .nullable()},
                             {"system_instruction", Schema::string().offloadable().nullable()},
                             {"tools", Schema::array(toolSchema()).nullable()},
                             // What a configuration holds is left to the API, which checks it and
                             // takes more than the reference says, such as a number as a string.
                             {"generation_config", Schema::object({}).nullable()},
                             {"agent_config", Schema::object({}).nullable()},
                             // One format, or a list of them, one per output modality.
                             {"response_format",
                              Schema::oneOf({Schema::object({}), Schema::array(Schema::object({}))})
                                  .nullable()},
                             {"stream", Schema::boolean().nullable()},
                             {"store", Schema::boolean().nullable()},
                             {"background", Schema::boolean().nullable()},
                             {"previous_interaction_id", Schema::string().nullable()},
                             // Opaque, with no documented size bound.
                             {"continuation_token", Schema::string().offloadable().nullable()},
                         })
              // A request targets a model or an agent, and configures the one it targets.
              .atMostOneOf({"model", "agent"})
              .atMostOneOf({"generation_config", "agent_config"})
              .customValidator(validateRequiredFields)
              // The API names an unknown field in its own error, and rejecting one here would
              // fail every field it gains until this list is edited.
              .allowUnknownFields(true),
          /*streamable_field_order=*/
          {
              "input",
              "input.text",
              "input.data",
              "input.uri",
              "input.content[].text",
              "input.content[].data",
              "input.content[].uri",
              "input.signature",
              "input[].text",
              "input[].data",
              "input[].uri",
              "input[].content[].text",
              "input[].content[].data",
              "input[].content[].uri",
              "input[].signature",
              "system_instruction",
              "tools[].description",
              "continuation_token",
          }},
      /*response_schema=*/ResponseSchema{}};
}

} // namespace GeminiInteractions
} // namespace AiProtocolManager
} // namespace HttpFilters
} // namespace Extensions
} // namespace Envoy
