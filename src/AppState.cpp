#include "AppState.h"
#include <cstring> // For strncpy

void to_json(json& j, const ImVec4& v) { j = {v.x, v.y, v.z, v.w}; }
void from_json(const json& j, ImVec4& v) { j[0].get_to(v.x); j[1].get_to(v.y); j[2].get_to(v.z); j[3].get_to(v.w); }

void to_json(json& j, const ImVec2& v) { j = {v.x, v.y}; }
void from_json(const json& j, ImVec2& v) { j[0].get_to(v.x); j[1].get_to(v.y); }

void to_json(json& j, const CropRectangle& r) { j = json{{"x", r.x}, {"y", r.y}, {"width", r.width}, {"height", r.height}}; }
void from_json(const json& j, CropRectangle& r) { j.at("x").get_to(r.x); j.at("y").get_to(r.y); j.at("width").get_to(r.width); j.at("height").get_to(r.height); }

void to_json(json& j, const TextPart& p) { j = json{ {"text", std::string(p.text)}, {"font_size_scale", p.font_size_scale}, {"offset_px", p.offset_px}, {"color", p.color}, {"use_main_color", p.use_main_color} }; }
void from_json(const json& j, TextPart& p) {
    std::string text_str; j.at("text").get_to(text_str);
    strncpy(p.text, text_str.c_str(), sizeof(p.text) - 1);
    p.text[sizeof(p.text) - 1] = '\0';
    if (j.contains("font_size_scale")) j.at("font_size_scale").get_to(p.font_size_scale);
    if (j.contains("offset_px")) j.at("offset_px").get_to(p.offset_px);
    if (j.contains("color")) j.at("color").get_to(p.color);
    if (j.contains("use_main_color")) j.at("use_main_color").get_to(p.use_main_color);
}

void to_json(json& j, const TextGroup& g) { j = json{ {"main_text", std::string(g.main_text)}, {"position_px", g.position_px}, {"main_font_size", g.main_font_size}, {"main_color", g.main_color}, {"prescript", g.prescript}, {"superscript", g.superscript}, {"subscript", g.subscript} }; }
void from_json(const json& j, TextGroup& g) {
    std::string text_str; j.at("main_text").get_to(text_str);
    strncpy(g.main_text, text_str.c_str(), sizeof(g.main_text) - 1);
    g.main_text[sizeof(g.main_text) - 1] = '\0';
    j.at("position_px").get_to(g.position_px);
    j.at("main_font_size").get_to(g.main_font_size);
    j.at("main_color").get_to(g.main_color);
    if (j.contains("prescript")) j.at("prescript").get_to(g.prescript);
    if (j.contains("superscript")) j.at("superscript").get_to(g.superscript);
    if (j.contains("subscript")) j.at("subscript").get_to(g.subscript);
}

void to_json(json& j, const TimeScaleMarker& m) { j = json{{"text", std::string(m.text)}, {"start_pos_px", m.start_pos_px}, {"length_px", m.length_px}, {"color", m.color}, {"thickness", m.thickness}, {"font_size", m.font_size}, {"font_color", m.font_color}}; }
void from_json(const json& j, TimeScaleMarker& m) {
    std::string text_str; j.at("text").get_to(text_str);
    strncpy(m.text, text_str.c_str(), sizeof(m.text) - 1);
    m.text[sizeof(m.text) - 1] = '\0';
    j.at("start_pos_px").get_to(m.start_pos_px); j.at("length_px").get_to(m.length_px);
    j.at("color").get_to(m.color);
    if(j.contains("thickness")) j.at("thickness").get_to(m.thickness); else m.thickness = 2.0f;
    if(j.contains("font_size")) j.at("font_size").get_to(m.font_size); else m.font_size = 14.0f;
    if(j.contains("font_color")) j.at("font_color").get_to(m.font_color); else m.font_color = {1.0f, 1.0f, 0.0f, 1.0f};
}

void to_json(json& j, const YAxisMarker& m) {
    j = json{
        {"text", std::string(m.text)},
        {"start_pos_px", m.start_pos_px},
        {"height_px", m.height_px},
        {"color", m.color},
        {"thickness", m.thickness},
        {"font_size", m.font_size},
        {"font_color", m.font_color},
        {"show_arrows", m.show_arrows}
    };
}
void from_json(const json& j, YAxisMarker& m) {
    std::string text_str; j.at("text").get_to(text_str);
    strncpy(m.text, text_str.c_str(), sizeof(m.text) - 1);
    m.text[sizeof(m.text) - 1] = '\0';
    j.at("start_pos_px").get_to(m.start_pos_px);
    j.at("height_px").get_to(m.height_px);
    j.at("color").get_to(m.color);
    if(j.contains("thickness")) j.at("thickness").get_to(m.thickness); else m.thickness = 2.0f;
    if(j.contains("font_size")) j.at("font_size").get_to(m.font_size); else m.font_size = 14.0f;
    if(j.contains("font_color")) j.at("font_color").get_to(m.font_color); else m.font_color = {0.0f, 1.0f, 1.0f, 1.0f};
    if(j.contains("show_arrows")) j.at("show_arrows").get_to(m.show_arrows); else m.show_arrows = true;
}

void to_json(json& j, const Signal& s) {
    j = json{
        {"ui_name", std::string(s.ui_name)},
        {"name_label", s.name_label},
        {"y_marker", s.y_marker}
    };
}
void from_json(const json& j, Signal& s) {
    if(j.contains("ui_name")) {
        std::string text_str; j.at("ui_name").get_to(text_str);
        strncpy(s.ui_name, text_str.c_str(), sizeof(s.ui_name) - 1);
        s.ui_name[sizeof(s.ui_name) - 1] = '\0';
    }
    j.at("name_label").get_to(s.name_label);
    j.at("y_marker").get_to(s.y_marker);
}

void to_json(json& j, const CropPreset& p) {
    j = json{
        {"name", p.name},
        {"rect", p.rect},
        {"text_groups", p.text_groups},
        {"signals", p.signals},
        {"scale_marker", p.scale_marker},
        {"calibration_length_mm", p.calibration_length_mm},
        {"output_long_side_px", p.output_long_side_px},
        {"output_dpi", p.output_dpi}
    };
}
void from_json(const json& j, CropPreset& p) {
    j.at("name").get_to(p.name);
    j.at("rect").get_to(p.rect);
    if (j.contains("text_groups")) j.at("text_groups").get_to(p.text_groups);
    if (j.contains("signals")) j.at("signals").get_to(p.signals);
    if (j.contains("scale_marker")) j.at("scale_marker").get_to(p.scale_marker);
    if (j.contains("calibration_length_mm")) j.at("calibration_length_mm").get_to(p.calibration_length_mm); else p.calibration_length_mm = 10.0f;
    if (j.contains("output_long_side_px")) j.at("output_long_side_px").get_to(p.output_long_side_px); else p.output_long_side_px = 1500;
    if (j.contains("output_dpi")) j.at("output_dpi").get_to(p.output_dpi); else p.output_dpi = 100;
}
