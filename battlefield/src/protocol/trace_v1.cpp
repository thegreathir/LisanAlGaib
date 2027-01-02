#include "lisan_al_gaib/protocol/trace_v1.hpp"

#include <bit>
#include <cstring>
#include <limits>
#include <string>

namespace lisan_al_gaib::protocol {

namespace {

class ByteReader {
public:
    explicit ByteReader(std::span<const std::byte> data) : data_(data) {}

    [[nodiscard]] std::size_t pos() const noexcept { return pos_; }
    [[nodiscard]] std::size_t size() const noexcept { return data_.size(); }
    [[nodiscard]] std::size_t remaining() const noexcept { return data_.size() - pos_; }

    std::uint8_t read_u8() {
        require(1);
        return static_cast<std::uint8_t>(data_[pos_++]);
    }

    std::uint16_t read_u16() {
        require(2);
        const std::uint16_t v =
            (static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(data_[pos_])) << 8) |
            static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(data_[pos_ + 1]));
        pos_ += 2;
        return v;
    }

    std::uint32_t read_u32() {
        require(4);
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            v = (v << 8) | static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(data_[pos_++]));
        }
        return v;
    }

    std::int32_t read_i32() {
        return std::bit_cast<std::int32_t>(read_u32());
    }

    std::uint64_t read_u64() {
        require(8);
        std::uint64_t v = 0;
        for (int i = 0; i < 8; ++i) {
            v = (v << 8) | static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(data_[pos_++]));
        }
        return v;
    }

    std::int64_t read_i64() {
        return std::bit_cast<std::int64_t>(read_u64());
    }

    double read_f64() {
        return std::bit_cast<double>(read_u64());
    }

    bool read_bool() {
        const std::uint8_t b = read_u8();
        if (b > 1) {
            throw TraceFormatError("Invalid bool byte: " + std::to_string(b));
        }
        return b == 1;
    }

    std::string read_str() {
        const std::uint16_t n = read_u16();
        require(n);
        std::string s(n, '\0');
        if (n > 0) {
            std::memcpy(s.data(), data_.data() + pos_, n);
            pos_ += n;
        }
        return s;
    }

    std::span<const std::byte> read_slice(std::size_t n) {
        require(n);
        const auto s = data_.subspan(pos_, n);
        pos_ += n;
        return s;
    }

private:
    void require(std::size_t n) const {
        if (n > remaining()) {
            throw TraceFormatError(
                "Truncated Trace v1 payload at offset " + std::to_string(pos_) +
                " (need " + std::to_string(n) + ", remaining " + std::to_string(remaining()) + ")"
            );
        }
    }

    std::span<const std::byte> data_;
    std::size_t pos_ = 0;
};

class ByteWriter {
public:
    explicit ByteWriter(std::vector<std::byte>& out) : out_(out) {}

    void write_u8(std::uint8_t v) {
        out_.push_back(static_cast<std::byte>(v));
    }

    void write_u16(std::uint16_t v) {
        out_.push_back(static_cast<std::byte>((v >> 8) & 0xFFU));
        out_.push_back(static_cast<std::byte>(v & 0xFFU));
    }

    void write_u32(std::uint32_t v) {
        out_.push_back(static_cast<std::byte>((v >> 24) & 0xFFU));
        out_.push_back(static_cast<std::byte>((v >> 16) & 0xFFU));
        out_.push_back(static_cast<std::byte>((v >> 8) & 0xFFU));
        out_.push_back(static_cast<std::byte>(v & 0xFFU));
    }

    void write_i32(std::int32_t v) {
        write_u32(std::bit_cast<std::uint32_t>(v));
    }

    void write_u64(std::uint64_t v) {
        for (int shift = 56; shift >= 0; shift -= 8) {
            out_.push_back(static_cast<std::byte>((v >> shift) & 0xFFU));
        }
    }

    void write_i64(std::int64_t v) {
        write_u64(std::bit_cast<std::uint64_t>(v));
    }

    void write_f64(double v) {
        write_u64(std::bit_cast<std::uint64_t>(v));
    }

    void write_bool(bool v) {
        write_u8(v ? 1 : 0);
    }

    void write_str(const std::string& s) {
        if (s.size() > std::numeric_limits<std::uint16_t>::max()) {
            throw TraceFormatError("String exceeds uint16 length limit");
        }
        write_u16(static_cast<std::uint16_t>(s.size()));
        const auto* ptr = reinterpret_cast<const std::byte*>(s.data());
        out_.insert(out_.end(), ptr, ptr + s.size());
    }

    void write_bytes(std::span<const std::byte> bytes) {
        out_.insert(out_.end(), bytes.begin(), bytes.end());
    }

private:
    std::vector<std::byte>& out_;
};

Phase parse_phase(std::uint8_t raw) {
    if (raw > static_cast<std::uint8_t>(Phase::Disconnect)) {
        throw TraceFormatError("Invalid Phase enum: " + std::to_string(raw));
    }
    return static_cast<Phase>(raw);
}

EventKind parse_event_kind(std::uint16_t raw) {
    if ((raw >= 0x0101 && raw <= 0x010F) || (raw >= 0x0201 && raw <= 0x021A)) {
        return static_cast<EventKind>(raw);
    }
    throw TraceFormatError("Unknown EventKind: " + std::to_string(raw));
}

std::vector<ParamEntry> read_param_entries(ByteReader& r) {
    const std::uint16_t count = r.read_u16();
    std::vector<ParamEntry> entries;
    entries.reserve(count);
    for (std::uint16_t i = 0; i < count; ++i) {
        ParamEntry e;
        e.key = r.read_str();
        const std::uint8_t tag_v = r.read_u8();
        switch (tag_v) {
            case static_cast<std::uint8_t>(ParamTag::Int64):
                e.tag = ParamTag::Int64;
                e.value = r.read_i64();
                break;
            case static_cast<std::uint8_t>(ParamTag::F64):
                e.tag = ParamTag::F64;
                e.value = r.read_f64();
                break;
            case static_cast<std::uint8_t>(ParamTag::Bool):
                e.tag = ParamTag::Bool;
                e.value = r.read_bool();
                break;
            case static_cast<std::uint8_t>(ParamTag::Str):
                e.tag = ParamTag::Str;
                e.value = r.read_str();
                break;
            default:
                throw TraceFormatError("Invalid ParamTag byte: " + std::to_string(tag_v));
        }
        entries.push_back(std::move(e));
    }
    return entries;
}

void write_param_entries(ByteWriter& w, const std::vector<ParamEntry>& entries) {
    if (entries.size() > std::numeric_limits<std::uint16_t>::max()) {
        throw TraceFormatError("ParamEntry count exceeds uint16 limit");
    }
    w.write_u16(static_cast<std::uint16_t>(entries.size()));
    for (const auto& e : entries) {
        w.write_str(e.key);
        w.write_u8(static_cast<std::uint8_t>(e.tag));
        switch (e.tag) {
            case ParamTag::Int64:
                w.write_i64(std::get<std::int64_t>(e.value));
                break;
            case ParamTag::F64:
                w.write_f64(std::get<double>(e.value));
                break;
            case ParamTag::Bool:
                w.write_bool(std::get<bool>(e.value));
                break;
            case ParamTag::Str:
                w.write_str(std::get<std::string>(e.value));
                break;
        }
    }
}

ObsPayload decode_obs_payload(EventKind kind, std::uint64_t bitmap, std::span<const std::byte> fields) {
    ByteReader r(fields);
    ObsPayload payload;

    auto require_zero_bitmap = [&]() {
        if (bitmap != 0) {
            throw TraceFormatError(
                "Unexpected presence_bitmap for " + std::string(to_string(kind))
            );
        }
    };

    switch (kind) {
        case EventKind::ObsInit: {
            require_zero_bitmap();
            ObsInit v;
            const std::uint8_t s = r.read_u8();
            if (s > 1) throw TraceFormatError("Invalid OBS_INIT side");
            v.side = static_cast<Side>(s);
            v.uniform = r.read_u8();
            if (v.uniform < 1 || v.uniform > 11) throw TraceFormatError("Invalid OBS_INIT unum");
            v.play_mode = r.read_str();
            payload = std::move(v);
            break;
        }
        case EventKind::ObsCoachInit: {
            require_zero_bitmap();
            const std::uint8_t s = r.read_u8();
            if (s > 1) throw TraceFormatError("Invalid OBS_COACH_INIT side");
            payload = ObsCoachInit{static_cast<Side>(s)};
            break;
        }
        case EventKind::ObsServerParam: {
            require_zero_bitmap();
            payload = ObsServerParam{read_param_entries(r)};
            break;
        }
        case EventKind::ObsPlayerParam: {
            require_zero_bitmap();
            payload = ObsPlayerParam{read_param_entries(r)};
            break;
        }
        case EventKind::ObsPlayerType: {
            require_zero_bitmap();
            payload = ObsPlayerType{read_param_entries(r)};
            break;
        }
        case EventKind::ObsSenseBody: {
            if (bitmap & ~0x3ULL) {
                throw TraceFormatError("Unknown OBS_SENSE_BODY presence bits");
            }
            ObsSenseBody v;
            v.time = r.read_i32();
            const std::uint8_t vq = r.read_u8();
            const std::uint8_t vw = r.read_u8();
            if (vq > 1) throw TraceFormatError("Invalid view_quality in OBS_SENSE_BODY");
            if (vw > 2) throw TraceFormatError("Invalid view_width in OBS_SENSE_BODY");
            v.view_quality = static_cast<ViewQuality>(vq);
            v.view_width = static_cast<ViewWidth>(vw);
            v.stamina = r.read_f64();
            v.effort = r.read_f64();
            v.stamina_capacity = r.read_f64();
            v.speed_mag = r.read_f64();
            v.speed_dir = r.read_f64();
            v.head_angle = r.read_f64();
            v.kick_count = r.read_u32();
            v.dash_count = r.read_u32();
            v.turn_count = r.read_u32();
            v.say_count = r.read_u32();
            v.turn_neck_count = r.read_u32();
            v.catch_count = r.read_u32();
            v.move_count = r.read_u32();
            v.change_view_count = r.read_u32();
            v.arm_movable = r.read_u32();
            v.arm_expires = r.read_u32();
            v.arm_target_dist = r.read_f64();
            v.arm_target_dir = r.read_f64();
            v.arm_count = r.read_u32();
            const std::uint8_t fs = r.read_u8();
            if (fs > 2) throw TraceFormatError("Invalid focus_target_side in OBS_SENSE_BODY");
            v.focus_target_side = static_cast<FocusSide>(fs);
            v.focus_target_unum = r.read_u8();
            v.focus_count = r.read_u32();
            v.tackle_expires = r.read_u32();
            v.tackle_count = r.read_u32();
            v.collision_mask = r.read_u8();
            v.foul_charged = r.read_u32();
            const std::uint8_t fc = r.read_u8();
            if (fc > 2) throw TraceFormatError("Invalid foul_card in OBS_SENSE_BODY");
            v.foul_card = static_cast<FoulCard>(fc);
            if (bitmap & (1ULL << 0)) {
                ObsSenseBody::FocusPoint fp;
                fp.dist = r.read_f64();
                fp.dir = r.read_f64();
                v.focus_point = fp;
            }
            if (bitmap & (1ULL << 1)) {
                v.change_focus_count = r.read_u32();
            }
            payload = std::move(v);
            break;
        }
        case EventKind::ObsSee: {
            require_zero_bitmap();
            ObsSee v;
            v.time = r.read_i32();
            const std::uint16_t count = r.read_u16();
            v.objects.reserve(count);
            for (std::uint16_t i = 0; i < count; ++i) {
                SeeObject obj;
                const std::uint8_t cls = r.read_u8();
                if (cls > 4) throw TraceFormatError("Unknown SeeObjClass");
                obj.obj_class = static_cast<SeeObjClass>(cls);
                obj.obj_flags = r.read_u8();
                if (obj.obj_flags & ~0x0FU) throw TraceFormatError("Unknown SeeObjFlags");
                const std::uint16_t mask = r.read_u16();
                if (mask & ~0x7FU) throw TraceFormatError("Unknown SeeObj presence bits");
                if (mask & (1U << 0)) obj.name = r.read_str();
                if (mask & (1U << 1)) obj.unum = r.read_u8();
                if (mask & (1U << 2)) obj.dist = r.read_f64();
                if (mask & (1U << 3)) obj.dir = r.read_f64();
                if (mask & (1U << 4)) {
                    const double dc = r.read_f64();
                    const double dirc = r.read_f64();
                    obj.vel_chg = SeeObject::VelChange{dc, dirc};
                }
                if (mask & (1U << 5)) {
                    const double bd = r.read_f64();
                    const double hd = r.read_f64();
                    obj.facing = SeeObject::Facing{bd, hd};
                }
                if (mask & (1U << 6)) obj.point_dir = r.read_f64();
                v.objects.push_back(std::move(obj));
            }
            payload = std::move(v);
            break;
        }
        case EventKind::ObsSeeGlobal: {
            require_zero_bitmap();
            ObsSeeGlobal v;
            v.time = r.read_i32();
            const std::uint16_t count = r.read_u16();
            v.objects.reserve(count);
            for (std::uint16_t i = 0; i < count; ++i) {
                SeeGlobalObject obj;
                const std::uint8_t cls = r.read_u8();
                if (cls > 2) throw TraceFormatError("Unknown SeeGlobalObjClass");
                obj.obj_class = static_cast<SeeGlobalObjClass>(cls);
                obj.obj_flags = r.read_u8();
                if (obj.obj_flags & ~0x3FU) throw TraceFormatError("Unknown SeeGlobalObjFlags");
                const std::uint16_t mask = r.read_u16();
                if (mask & ~0x3FU) throw TraceFormatError("Unknown SeeGlobalObj presence bits");
                if (mask & (1U << 0)) obj.name = r.read_str();
                if (mask & (1U << 1)) obj.unum = r.read_u8();
                if (mask & (1U << 2)) {
                    const double x = r.read_f64();
                    const double y = r.read_f64();
                    obj.pos = SeeGlobalObject::Pos{x, y};
                }
                if (mask & (1U << 3)) {
                    const double vx = r.read_f64();
                    const double vy = r.read_f64();
                    obj.vel = SeeGlobalObject::Vel{vx, vy};
                }
                if (mask & (1U << 4)) {
                    const double b = r.read_f64();
                    const double n = r.read_f64();
                    obj.angles = SeeGlobalObject::Angles{b, n};
                }
                if (mask & (1U << 5)) obj.point_dir = r.read_f64();
                v.objects.push_back(std::move(obj));
            }
            payload = std::move(v);
            break;
        }
        case EventKind::ObsHear: {
            if (bitmap & ~0x1FULL) {
                throw TraceFormatError("Unknown OBS_HEAR presence bits");
            }
            ObsHear v;
            v.time = r.read_i32();
            const std::uint8_t sk = r.read_u8();
            if (sk > static_cast<std::uint8_t>(HearSenderKind::CoachPlayerAudio)) {
                throw TraceFormatError("Unknown HearSenderKind");
            }
            v.sender_kind = static_cast<HearSenderKind>(sk);
            if (bitmap & (1ULL << 0)) v.direction = r.read_f64();
            if (bitmap & (1ULL << 1)) v.unum = r.read_u8();
            if (bitmap & (1ULL << 2)) v.sender_name = r.read_str();
            if (bitmap & (1ULL << 3)) v.message = r.read_str();
            v.is_structured_clang = (bitmap & (1ULL << 4)) != 0;
            payload = std::move(v);
            break;
        }
        case EventKind::ObsClangVer: {
            require_zero_bitmap();
            ObsClangVer v;
            v.player_name = r.read_str();
            v.min_ver = r.read_i32();
            v.max_ver = r.read_i32();
            payload = std::move(v);
            break;
        }
        case EventKind::ObsThink: {
            require_zero_bitmap();
            payload = ObsThink{};
            break;
        }
        case EventKind::ObsOk: {
            require_zero_bitmap();
            ObsOk v;
            v.subcommand = r.read_str();
            const std::uint16_t argc = r.read_u16();
            v.args.reserve(argc);
            for (std::uint16_t i = 0; i < argc; ++i) {
                v.args.push_back(r.read_str());
            }
            payload = std::move(v);
            break;
        }
        case EventKind::ObsChangePlayerType: {
            if (bitmap & ~1ULL) {
                throw TraceFormatError("Unknown OBS_CHANGE_PLAYER_TYPE presence bits");
            }
            ObsChangePlayerType v;
            v.unum = r.read_u8();
            if (bitmap & 1ULL) {
                v.player_type = r.read_i32();
            }
            payload = std::move(v);
            break;
        }
        case EventKind::ObsScore: {
            require_zero_bitmap();
            ObsScore v;
            v.time = r.read_i32();
            v.our_score = r.read_i32();
            v.opp_score = r.read_i32();
            payload = std::move(v);
            break;
        }
        case EventKind::ObsWarning: {
            require_zero_bitmap();
            payload = ObsWarning{r.read_str()};
            break;
        }
        default:
            throw TraceFormatError("Non-OBS EventKind in OBS stream");
    }

    if (r.remaining() != 0) {
        throw TraceFormatError(
            "Trailing unparsed bytes in " + std::string(to_string(kind)) +
            " payload: " + std::to_string(r.remaining()) + " bytes"
        );
    }
    return payload;
}

CmdPayload decode_cmd_payload(EventKind kind, std::uint64_t bitmap, std::span<const std::byte> fields) {
    ByteReader r(fields);
    CmdPayload payload;

    auto require_zero_bitmap = [&]() {
        if (bitmap != 0) {
            throw TraceFormatError(
                "Unexpected presence_bitmap for " + std::string(to_string(kind))
            );
        }
    };

    switch (kind) {
        case EventKind::CmdInit: {
            if (bitmap & ~0x3ULL) throw TraceFormatError("Unknown CMD_INIT presence bits");
            CmdInit v;
            v.team_name = r.read_str();
            v.version = r.read_f64();
            v.goalie = (bitmap & (1ULL << 0)) != 0;
            if (bitmap & (1ULL << 1)) {
                v.coach_name = r.read_str();
            }
            payload = std::move(v);
            break;
        }
        case EventKind::CmdSynchSee:
            require_zero_bitmap();
            payload = CmdSynchSee{};
            break;
        case EventKind::CmdClang: {
            require_zero_bitmap();
            const std::int32_t mn = r.read_i32();
            const std::int32_t mx = r.read_i32();
            payload = CmdClang{mn, mx};
            break;
        }
        case EventKind::CmdEar: {
            if (bitmap & ~0x3ULL) throw TraceFormatError("Unknown CMD_EAR presence bits");
            CmdEar v;
            v.mode = r.read_u8();
            if (v.mode > 1) throw TraceFormatError("Invalid CMD_EAR mode");
            if (bitmap & 1ULL) {
                const std::uint8_t t = r.read_u8();
                if (t > 1) throw TraceFormatError("Invalid CMD_EAR team");
                v.team = t;
            }
            if (bitmap & 2ULL) {
                const std::uint8_t k = r.read_u8();
                if (k > 1) throw TraceFormatError("Invalid CMD_EAR kind");
                v.kind = k;
            }
            payload = std::move(v);
            break;
        }
        case EventKind::CmdCompression:
            require_zero_bitmap();
            payload = CmdCompression{r.read_i32()};
            break;
        case EventKind::CmdMove: {
            require_zero_bitmap();
            const double x = r.read_f64();
            const double y = r.read_f64();
            payload = CmdMove{x, y};
            break;
        }
        case EventKind::CmdDash: {
            if (bitmap & ~1ULL) throw TraceFormatError("Unknown CMD_DASH presence bits");
            CmdDash v;
            v.power = r.read_f64();
            if (bitmap & 1ULL) v.dir = r.read_f64();
            payload = std::move(v);
            break;
        }
        case EventKind::CmdTurn:
            require_zero_bitmap();
            payload = CmdTurn{r.read_f64()};
            break;
        case EventKind::CmdKick: {
            require_zero_bitmap();
            const double p = r.read_f64();
            const double d = r.read_f64();
            payload = CmdKick{p, d};
            break;
        }
        case EventKind::CmdTackle: {
            if (bitmap & ~1ULL) throw TraceFormatError("Unknown CMD_TACKLE presence bits");
            CmdTackle v;
            v.power_or_dir = r.read_f64();
            if (bitmap & 1ULL) v.foul = r.read_bool();
            payload = std::move(v);
            break;
        }
        case EventKind::CmdCatch:
            require_zero_bitmap();
            payload = CmdCatch{r.read_f64()};
            break;
        case EventKind::CmdTurnNeck:
            require_zero_bitmap();
            payload = CmdTurnNeck{r.read_f64()};
            break;
        case EventKind::CmdChangeView: {
            if (bitmap & ~1ULL) throw TraceFormatError("Unknown CMD_CHANGE_VIEW presence bits");
            CmdChangeView v;
            const std::uint8_t w = r.read_u8();
            if (w > 2) throw TraceFormatError("Invalid CMD_CHANGE_VIEW width");
            v.width = static_cast<ViewWidth>(w);
            if (bitmap & 1ULL) {
                const std::uint8_t q = r.read_u8();
                if (q > 1) throw TraceFormatError("Invalid CMD_CHANGE_VIEW quality");
                v.quality = static_cast<ViewQuality>(q);
            }
            payload = std::move(v);
            break;
        }
        case EventKind::CmdChangeFocus: {
            require_zero_bitmap();
            const double md = r.read_f64();
            const double mdir = r.read_f64();
            payload = CmdChangeFocus{md, mdir};
            break;
        }
        case EventKind::CmdAttentionto: {
            if (bitmap & ~1ULL) throw TraceFormatError("Unknown CMD_ATTENTIONTO presence bits");
            CmdAttentionto v;
            const std::uint8_t m = r.read_u8();
            if (m > 2) throw TraceFormatError("Invalid CMD_ATTENTIONTO mode");
            v.mode = static_cast<AttentionMode>(m);
            if (bitmap & 1ULL) v.unum = r.read_u8();
            payload = std::move(v);
            break;
        }
        case EventKind::CmdDone:
            require_zero_bitmap();
            payload = CmdDone{};
            break;
        case EventKind::CmdBye:
            require_zero_bitmap();
            payload = CmdBye{};
            break;
        case EventKind::CmdSay:
            require_zero_bitmap();
            payload = CmdSay{r.read_str()};
            break;
        case EventKind::CmdPointto: {
            if (bitmap & ~1ULL) throw TraceFormatError("Unknown CMD_POINTTO presence bits");
            CmdPointto v;
            v.mode = r.read_u8();
            if (v.mode > 1) throw TraceFormatError("Invalid CMD_POINTTO mode");
            if (v.mode == 1) {
                if ((bitmap & 1ULL) == 0) {
                    throw TraceFormatError("CMD_POINTTO mode=on requires presence bit 0");
                }
                const double dist = r.read_f64();
                const double dir = r.read_f64();
                v.target = CmdPointto::Target{dist, dir};
            } else if ((bitmap & 1ULL) != 0) {
                throw TraceFormatError("CMD_POINTTO mode=off must not set presence bit 0");
            }
            payload = std::move(v);
            break;
        }
        case EventKind::CmdEye: {
            require_zero_bitmap();
            const std::uint8_t m = r.read_u8();
            if (m > 1) throw TraceFormatError("Invalid CMD_EYE mode");
            payload = CmdEye{m};
            break;
        }
        case EventKind::CmdTeamNames:
            require_zero_bitmap();
            payload = CmdTeamNames{};
            break;
        case EventKind::CmdLook:
            require_zero_bitmap();
            payload = CmdLook{};
            break;
        case EventKind::CmdCheckBall:
            require_zero_bitmap();
            payload = CmdCheckBall{};
            break;
        case EventKind::CmdChangePlayerType: {
            if (bitmap & ~1ULL) throw TraceFormatError("Unknown CMD_CHANGE_PLAYER_TYPE presence bits");
            CmdChangePlayerType v;
            v.unum = r.read_u8();
            if (v.unum < 1 || v.unum > 11) {
                throw TraceFormatError("Invalid CMD_CHANGE_PLAYER_TYPE unum");
            }
            const std::uint8_t is_goalie = r.read_u8();
            if (is_goalie > 1) throw TraceFormatError("Invalid CMD_CHANGE_PLAYER_TYPE is_goalie");
            v.is_goalie_swap = (is_goalie == 1);
            if (!v.is_goalie_swap) {
                if ((bitmap & 1ULL) == 0) {
                    throw TraceFormatError("CMD_CHANGE_PLAYER_TYPE requires player_type bit 0");
                }
                v.player_type = r.read_i32();
            } else if ((bitmap & 1ULL) != 0) {
                throw TraceFormatError("CMD_CHANGE_PLAYER_TYPE goalie swap must not set bit 0");
            }
            payload = std::move(v);
            break;
        }
        case EventKind::CmdCoachSay:
            require_zero_bitmap();
            payload = CmdCoachSay{r.read_str()};
            break;
        case EventKind::CmdTeamGraphic: {
            require_zero_bitmap();
            CmdTeamGraphic v;
            v.x = r.read_i32();
            v.y = r.read_i32();
            const std::uint16_t rows = r.read_u16();
            v.rows.reserve(rows);
            for (std::uint16_t i = 0; i < rows; ++i) {
                v.rows.push_back(r.read_str());
            }
            payload = std::move(v);
            break;
        }
        default:
            throw TraceFormatError("Non-CMD EventKind in CMD stream");
    }

    if (r.remaining() != 0) {
        throw TraceFormatError(
            "Trailing unparsed bytes in " + std::string(to_string(kind)) +
            " payload: " + std::to_string(r.remaining()) + " bytes"
        );
    }
    return payload;
}

std::pair<std::uint64_t, std::vector<std::byte>> encode_obs_payload(const ObsPayload& payload) {
    std::uint64_t bitmap = 0;
    std::vector<std::byte> buf;
    ByteWriter w(buf);

    std::visit(
        [&](const auto& v) {
            using T = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<T, ObsInit>) {
                w.write_u8(static_cast<std::uint8_t>(v.side));
                w.write_u8(v.uniform);
                w.write_str(v.play_mode);
            } else if constexpr (std::is_same_v<T, ObsCoachInit>) {
                w.write_u8(static_cast<std::uint8_t>(v.side));
            } else if constexpr (std::is_same_v<T, ObsServerParam> ||
                                 std::is_same_v<T, ObsPlayerParam> ||
                                 std::is_same_v<T, ObsPlayerType>) {
                write_param_entries(w, v.entries);
            } else if constexpr (std::is_same_v<T, ObsSenseBody>) {
                w.write_i32(v.time);
                w.write_u8(static_cast<std::uint8_t>(v.view_quality));
                w.write_u8(static_cast<std::uint8_t>(v.view_width));
                w.write_f64(v.stamina);
                w.write_f64(v.effort);
                w.write_f64(v.stamina_capacity);
                w.write_f64(v.speed_mag);
                w.write_f64(v.speed_dir);
                w.write_f64(v.head_angle);
                w.write_u32(v.kick_count);
                w.write_u32(v.dash_count);
                w.write_u32(v.turn_count);
                w.write_u32(v.say_count);
                w.write_u32(v.turn_neck_count);
                w.write_u32(v.catch_count);
                w.write_u32(v.move_count);
                w.write_u32(v.change_view_count);
                w.write_u32(v.arm_movable);
                w.write_u32(v.arm_expires);
                w.write_f64(v.arm_target_dist);
                w.write_f64(v.arm_target_dir);
                w.write_u32(v.arm_count);
                w.write_u8(static_cast<std::uint8_t>(v.focus_target_side));
                w.write_u8(v.focus_target_unum);
                w.write_u32(v.focus_count);
                w.write_u32(v.tackle_expires);
                w.write_u32(v.tackle_count);
                w.write_u8(v.collision_mask);
                w.write_u32(v.foul_charged);
                w.write_u8(static_cast<std::uint8_t>(v.foul_card));
                if (v.focus_point) {
                    bitmap |= (1ULL << 0);
                    w.write_f64(v.focus_point->dist);
                    w.write_f64(v.focus_point->dir);
                }
                if (v.change_focus_count) {
                    bitmap |= (1ULL << 1);
                    w.write_u32(*v.change_focus_count);
                }
            } else if constexpr (std::is_same_v<T, ObsSee>) {
                w.write_i32(v.time);
                if (v.objects.size() > std::numeric_limits<std::uint16_t>::max()) {
                    throw TraceFormatError("OBS_SEE object_count exceeds uint16");
                }
                w.write_u16(static_cast<std::uint16_t>(v.objects.size()));
                for (const auto& obj : v.objects) {
                    std::uint16_t mask = 0;
                    if (obj.name) mask |= (1U << 0);
                    if (obj.unum) mask |= (1U << 1);
                    if (obj.dist) mask |= (1U << 2);
                    if (obj.dir) mask |= (1U << 3);
                    if (obj.vel_chg) mask |= (1U << 4);
                    if (obj.facing) mask |= (1U << 5);
                    if (obj.point_dir) mask |= (1U << 6);
                    w.write_u8(static_cast<std::uint8_t>(obj.obj_class));
                    w.write_u8(obj.obj_flags);
                    w.write_u16(mask);
                    if (obj.name) w.write_str(*obj.name);
                    if (obj.unum) w.write_u8(*obj.unum);
                    if (obj.dist) w.write_f64(*obj.dist);
                    if (obj.dir) w.write_f64(*obj.dir);
                    if (obj.vel_chg) {
                        w.write_f64(obj.vel_chg->dist_chg);
                        w.write_f64(obj.vel_chg->dir_chg);
                    }
                    if (obj.facing) {
                        w.write_f64(obj.facing->body_dir);
                        w.write_f64(obj.facing->head_dir);
                    }
                    if (obj.point_dir) w.write_f64(*obj.point_dir);
                }
            } else if constexpr (std::is_same_v<T, ObsSeeGlobal>) {
                w.write_i32(v.time);
                if (v.objects.size() > std::numeric_limits<std::uint16_t>::max()) {
                    throw TraceFormatError("OBS_SEE_GLOBAL object_count exceeds uint16");
                }
                w.write_u16(static_cast<std::uint16_t>(v.objects.size()));
                for (const auto& obj : v.objects) {
                    std::uint16_t mask = 0;
                    if (obj.name) mask |= (1U << 0);
                    if (obj.unum) mask |= (1U << 1);
                    if (obj.pos) mask |= (1U << 2);
                    if (obj.vel) mask |= (1U << 3);
                    if (obj.angles) mask |= (1U << 4);
                    if (obj.point_dir) mask |= (1U << 5);
                    w.write_u8(static_cast<std::uint8_t>(obj.obj_class));
                    w.write_u8(obj.obj_flags);
                    w.write_u16(mask);
                    if (obj.name) w.write_str(*obj.name);
                    if (obj.unum) w.write_u8(*obj.unum);
                    if (obj.pos) {
                        w.write_f64(obj.pos->x);
                        w.write_f64(obj.pos->y);
                    }
                    if (obj.vel) {
                        w.write_f64(obj.vel->vx);
                        w.write_f64(obj.vel->vy);
                    }
                    if (obj.angles) {
                        w.write_f64(obj.angles->body);
                        w.write_f64(obj.angles->neck);
                    }
                    if (obj.point_dir) w.write_f64(*obj.point_dir);
                }
            } else if constexpr (std::is_same_v<T, ObsHear>) {
                w.write_i32(v.time);
                w.write_u8(static_cast<std::uint8_t>(v.sender_kind));
                if (v.direction) {
                    bitmap |= (1ULL << 0);
                    w.write_f64(*v.direction);
                }
                if (v.unum) {
                    bitmap |= (1ULL << 1);
                    w.write_u8(*v.unum);
                }
                if (v.sender_name) {
                    bitmap |= (1ULL << 2);
                    w.write_str(*v.sender_name);
                }
                if (v.message) {
                    bitmap |= (1ULL << 3);
                    w.write_str(*v.message);
                }
                if (v.is_structured_clang) {
                    bitmap |= (1ULL << 4);
                }
            } else if constexpr (std::is_same_v<T, ObsClangVer>) {
                w.write_str(v.player_name);
                w.write_i32(v.min_ver);
                w.write_i32(v.max_ver);
            } else if constexpr (std::is_same_v<T, ObsThink>) {
                // empty
            } else if constexpr (std::is_same_v<T, ObsOk>) {
                w.write_str(v.subcommand);
                if (v.args.size() > std::numeric_limits<std::uint16_t>::max()) {
                    throw TraceFormatError("OBS_OK arg_count exceeds uint16");
                }
                w.write_u16(static_cast<std::uint16_t>(v.args.size()));
                for (const auto& a : v.args) {
                    w.write_str(a);
                }
            } else if constexpr (std::is_same_v<T, ObsChangePlayerType>) {
                w.write_u8(v.unum);
                if (v.player_type) {
                    bitmap |= (1ULL << 0);
                    w.write_i32(*v.player_type);
                }
            } else if constexpr (std::is_same_v<T, ObsScore>) {
                w.write_i32(v.time);
                w.write_i32(v.our_score);
                w.write_i32(v.opp_score);
            } else if constexpr (std::is_same_v<T, ObsWarning>) {
                w.write_str(v.message);
            }
        },
        payload
    );

    return {bitmap, std::move(buf)};
}

std::pair<std::uint64_t, std::vector<std::byte>> encode_cmd_payload(const CmdPayload& payload) {
    std::uint64_t bitmap = 0;
    std::vector<std::byte> buf;
    ByteWriter w(buf);

    std::visit(
        [&](const auto& v) {
            using T = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<T, CmdInit>) {
                w.write_str(v.team_name);
                w.write_f64(v.version);
                if (v.goalie) bitmap |= (1ULL << 0);
                if (v.coach_name) {
                    bitmap |= (1ULL << 1);
                    w.write_str(*v.coach_name);
                }
            } else if constexpr (std::is_same_v<T, CmdSynchSee> ||
                                 std::is_same_v<T, CmdDone> ||
                                 std::is_same_v<T, CmdBye> ||
                                 std::is_same_v<T, CmdTeamNames> ||
                                 std::is_same_v<T, CmdLook> ||
                                 std::is_same_v<T, CmdCheckBall>) {
                // empty
            } else if constexpr (std::is_same_v<T, CmdClang>) {
                w.write_i32(v.min_ver);
                w.write_i32(v.max_ver);
            } else if constexpr (std::is_same_v<T, CmdEar>) {
                w.write_u8(v.mode);
                if (v.team) {
                    bitmap |= (1ULL << 0);
                    w.write_u8(*v.team);
                }
                if (v.kind) {
                    bitmap |= (1ULL << 1);
                    w.write_u8(*v.kind);
                }
            } else if constexpr (std::is_same_v<T, CmdCompression>) {
                w.write_i32(v.level);
            } else if constexpr (std::is_same_v<T, CmdMove>) {
                w.write_f64(v.x);
                w.write_f64(v.y);
            } else if constexpr (std::is_same_v<T, CmdDash>) {
                w.write_f64(v.power);
                if (v.dir) {
                    bitmap |= (1ULL << 0);
                    w.write_f64(*v.dir);
                }
            } else if constexpr (std::is_same_v<T, CmdTurn> || std::is_same_v<T, CmdTurnNeck>) {
                w.write_f64(v.moment);
            } else if constexpr (std::is_same_v<T, CmdKick>) {
                w.write_f64(v.power);
                w.write_f64(v.dir);
            } else if constexpr (std::is_same_v<T, CmdTackle>) {
                w.write_f64(v.power_or_dir);
                if (v.foul) {
                    bitmap |= (1ULL << 0);
                    w.write_bool(*v.foul);
                }
            } else if constexpr (std::is_same_v<T, CmdCatch>) {
                w.write_f64(v.dir);
            } else if constexpr (std::is_same_v<T, CmdChangeView>) {
                w.write_u8(static_cast<std::uint8_t>(v.width));
                if (v.quality) {
                    bitmap |= (1ULL << 0);
                    w.write_u8(static_cast<std::uint8_t>(*v.quality));
                }
            } else if constexpr (std::is_same_v<T, CmdChangeFocus>) {
                w.write_f64(v.moment_dist);
                w.write_f64(v.moment_dir);
            } else if constexpr (std::is_same_v<T, CmdAttentionto>) {
                w.write_u8(static_cast<std::uint8_t>(v.mode));
                if (v.unum) {
                    bitmap |= (1ULL << 0);
                    w.write_u8(*v.unum);
                }
            } else if constexpr (std::is_same_v<T, CmdSay>) {
                w.write_str(v.message);
            } else if constexpr (std::is_same_v<T, CmdPointto>) {
                w.write_u8(v.mode);
                if (v.target) {
                    bitmap |= (1ULL << 0);
                    w.write_f64(v.target->dist);
                    w.write_f64(v.target->dir);
                }
            } else if constexpr (std::is_same_v<T, CmdEye>) {
                w.write_u8(v.mode);
            } else if constexpr (std::is_same_v<T, CmdChangePlayerType>) {
                w.write_u8(v.unum);
                w.write_u8(v.is_goalie_swap ? 1 : 0);
                if (v.player_type) {
                    bitmap |= (1ULL << 0);
                    w.write_i32(*v.player_type);
                }
            } else if constexpr (std::is_same_v<T, CmdCoachSay>) {
                w.write_str(v.canonical_message);
            } else if constexpr (std::is_same_v<T, CmdTeamGraphic>) {
                w.write_i32(v.x);
                w.write_i32(v.y);
                if (v.rows.size() > std::numeric_limits<std::uint16_t>::max()) {
                    throw TraceFormatError("CMD_TEAM_GRAPHIC row_count exceeds uint16");
                }
                w.write_u16(static_cast<std::uint16_t>(v.rows.size()));
                for (const auto& row : v.rows) {
                    w.write_str(row);
                }
            }
        },
        payload
    );

    return {bitmap, std::move(buf)};
}

} // namespace

TraceHeader decode_trace_header(std::span<const std::byte> data) {
    if (data.size() < kTraceHeaderSize) {
        throw TraceFormatError("Truncated Trace v1 header");
    }
    for (std::size_t i = 0; i < kTraceMagic.size(); ++i) {
        if (std::to_integer<std::uint8_t>(data[i]) != kTraceMagic[i]) {
            throw TraceFormatError("Invalid Trace v1 magic");
        }
    }
    ByteReader r(data.subspan(kTraceMagic.size(), kTraceHeaderSize - kTraceMagic.size()));
    TraceHeader hdr;
    hdr.schema_version = r.read_u16();
    const std::uint8_t side_v = r.read_u8();
    hdr.uniform = r.read_u8();
    const std::uint8_t dir_v = r.read_u8();
    const std::uint8_t role_v = r.read_u8();
    hdr.header_flags = r.read_u16();
    if (side_v > 1) throw TraceFormatError("Invalid side byte in Trace v1 header");
    if (dir_v > 1) throw TraceFormatError("Invalid direction byte in Trace v1 header");
    if (role_v > 1) throw TraceFormatError("Invalid agent_role byte in Trace v1 header");
    hdr.side = static_cast<Side>(side_v);
    hdr.direction = static_cast<Direction>(dir_v);
    hdr.agent_role = static_cast<AgentRole>(role_v);
    validate_header(hdr);
    return hdr;
}

std::vector<std::byte> encode_trace_header(const TraceHeader& header) {
    validate_header(header);
    std::vector<std::byte> out;
    out.reserve(kTraceHeaderSize);
    for (std::uint8_t b : kTraceMagic) {
        out.push_back(static_cast<std::byte>(b));
    }
    ByteWriter w(out);
    w.write_u16(header.schema_version);
    w.write_u8(static_cast<std::uint8_t>(header.side));
    w.write_u8(header.uniform);
    w.write_u8(static_cast<std::uint8_t>(header.direction));
    w.write_u8(static_cast<std::uint8_t>(header.agent_role));
    w.write_u16(header.header_flags);
    return out;
}

ObsStream decode_obs_stream(std::span<const std::byte> data, std::optional<AgentId> expected_agent) {
    if (data.empty()) {
        throw TraceFormatError("Empty Trace v1 OBS stream");
    }
    ObsStream stream;
    stream.header = decode_trace_header(data);
    if (stream.header.direction != Direction::Obs) {
        throw TraceFormatError("Expected OBS direction in Trace v1 header");
    }
    if (expected_agent && stream.header.agent_id() != *expected_agent) {
        throw TraceFormatError(
            "Trace v1 header agent " + stream.header.agent_id().to_string() +
            " != expected " + expected_agent->to_string()
        );
    }

    ByteReader r(data.subspan(kTraceHeaderSize));
    std::uint64_t expected_idx = 0;
    while (r.remaining() > 0) {
        const std::size_t rec_start = kTraceHeaderSize + r.pos();
        const std::uint32_t body_len = r.read_u32();
        if (body_len < kTraceRecordMetaSize) {
            throw TraceFormatError("Record payload_length smaller than 29-byte metadata envelope");
        }
        const auto body = r.read_slice(body_len);
        ByteReader br(body);
        const std::uint64_t stream_index = br.read_u64();
        if (stream_index != expected_idx) {
            throw TraceFormatError(
                "Non-monotonic stream_index: got " + std::to_string(stream_index) +
                ", expected " + std::to_string(expected_idx)
            );
        }
        ObsEvent ev;
        ev.stream_index = stream_index;
        ev.cycle = br.read_i32();
        ev.stopped_count = br.read_u32();
        ev.phase = parse_phase(br.read_u8());
        ev.message_ordinal = br.read_u16();
        const EventKind kind = parse_event_kind(br.read_u16());
        const std::uint64_t bitmap = br.read_u64();

        if (!is_kind_allowed(stream.header.agent_role, Direction::Obs, kind)) {
            throw TraceFormatError(
                "Disallowed OBS EventKind " + std::string(to_string(kind)) +
                " for role " + std::string(to_string(stream.header.agent_role))
            );
        }
        ev.payload = decode_obs_payload(kind, bitmap, body.subspan(kTraceRecordMetaSize));
        validate_obs_event(stream.header.agent_role, ev);

        stream.events.push_back(std::move(ev));
        stream.record_spans.push_back(ByteSpan{rec_start, kTraceRecordLenSize + body_len});
        ++expected_idx;
    }

    if (stream.events.empty()) {
        throw TraceFormatError("Header-only Trace v1 OBS stream (must contain >= 1 record)");
    }
    return stream;
}

CmdStream decode_cmd_stream(std::span<const std::byte> data, std::optional<AgentId> expected_agent) {
    if (data.empty()) {
        throw TraceFormatError("Empty Trace v1 CMD stream");
    }
    CmdStream stream;
    stream.header = decode_trace_header(data);
    if (stream.header.direction != Direction::Cmd) {
        throw TraceFormatError("Expected CMD direction in Trace v1 header");
    }
    if (expected_agent && stream.header.agent_id() != *expected_agent) {
        throw TraceFormatError(
            "Trace v1 header agent " + stream.header.agent_id().to_string() +
            " != expected " + expected_agent->to_string()
        );
    }

    ByteReader r(data.subspan(kTraceHeaderSize));
    std::uint64_t expected_idx = 0;
    while (r.remaining() > 0) {
        const std::size_t rec_start = kTraceHeaderSize + r.pos();
        const std::uint32_t body_len = r.read_u32();
        if (body_len < kTraceRecordMetaSize) {
            throw TraceFormatError("Record payload_length smaller than 29-byte metadata envelope");
        }
        const auto body = r.read_slice(body_len);
        ByteReader br(body);
        const std::uint64_t stream_index = br.read_u64();
        if (stream_index != expected_idx) {
            throw TraceFormatError(
                "Non-monotonic stream_index: got " + std::to_string(stream_index) +
                ", expected " + std::to_string(expected_idx)
            );
        }
        CmdEvent ev;
        ev.stream_index = stream_index;
        ev.cycle = br.read_i32();
        ev.stopped_count = br.read_u32();
        ev.phase = parse_phase(br.read_u8());
        ev.message_ordinal = br.read_u16();
        const EventKind kind = parse_event_kind(br.read_u16());
        const std::uint64_t bitmap = br.read_u64();

        if (!is_kind_allowed(stream.header.agent_role, Direction::Cmd, kind)) {
            throw TraceFormatError(
                "Disallowed CMD EventKind " + std::string(to_string(kind)) +
                " for role " + std::string(to_string(stream.header.agent_role))
            );
        }
        ev.payload = decode_cmd_payload(kind, bitmap, body.subspan(kTraceRecordMetaSize));
        validate_cmd_event(stream.header.agent_role, ev);

        stream.events.push_back(std::move(ev));
        stream.record_spans.push_back(ByteSpan{rec_start, kTraceRecordLenSize + body_len});
        ++expected_idx;
    }

    if (stream.events.empty()) {
        throw TraceFormatError("Header-only Trace v1 CMD stream (must contain >= 1 record)");
    }
    return stream;
}

void append_record(std::vector<std::byte>& out, AgentRole role, std::uint64_t i, const ObsEvent& ev) {
    ByteWriter w(out);
    if (ev.stream_index != i) {
        throw TraceFormatError("Non-monotonic stream_index while encoding OBS stream");
    }
    validate_obs_event(role, ev);
    const auto [bitmap, fields] = encode_obs_payload(ev.payload);
    const std::uint32_t body_len = static_cast<std::uint32_t>(kTraceRecordMetaSize + fields.size());
    w.write_u32(body_len);
    w.write_u64(ev.stream_index);
    w.write_i32(ev.cycle);
    w.write_u32(ev.stopped_count);
    w.write_u8(static_cast<std::uint8_t>(ev.phase));
    w.write_u16(ev.message_ordinal);
    w.write_u16(static_cast<std::uint16_t>(ev.kind()));
    w.write_u64(bitmap);
    w.write_bytes(fields);
}

std::vector<std::byte> encode_obs_stream(const ObsStream& stream) {
    if (stream.header.direction != Direction::Obs) {
        throw TraceFormatError("encode_obs_stream requires Direction::Obs header");
    }
    if (stream.events.empty()) {
        throw TraceFormatError("Cannot encode empty Trace v1 OBS stream");
    }
    std::vector<std::byte> out = encode_trace_header(stream.header);
    for (std::uint64_t i = 0; i < stream.events.size(); ++i) {
        append_record(out, stream.header.agent_role, i, stream.events[i]);
    }
    return out;
}

void append_record(std::vector<std::byte>& out, AgentRole role, std::uint64_t i, const CmdEvent& ev) {
    ByteWriter w(out);
    if (ev.stream_index != i) {
        throw TraceFormatError("Non-monotonic stream_index while encoding CMD stream");
    }
    validate_cmd_event(role, ev);
    const auto [bitmap, fields] = encode_cmd_payload(ev.payload);
    const std::uint32_t body_len = static_cast<std::uint32_t>(kTraceRecordMetaSize + fields.size());
    w.write_u32(body_len);
    w.write_u64(ev.stream_index);
    w.write_i32(ev.cycle);
    w.write_u32(ev.stopped_count);
    w.write_u8(static_cast<std::uint8_t>(ev.phase));
    w.write_u16(ev.message_ordinal);
    w.write_u16(static_cast<std::uint16_t>(ev.kind()));
    w.write_u64(bitmap);
    w.write_bytes(fields);
}

std::vector<std::byte> encode_cmd_stream(const CmdStream& stream) {
    if (stream.header.direction != Direction::Cmd) {
        throw TraceFormatError("encode_cmd_stream requires Direction::Cmd header");
    }
    if (stream.events.empty()) {
        throw TraceFormatError("Cannot encode empty Trace v1 CMD stream");
    }
    std::vector<std::byte> out = encode_trace_header(stream.header);
    for (std::uint64_t i = 0; i < stream.events.size(); ++i) {
        append_record(out, stream.header.agent_role, i, stream.events[i]);
    }
    return out;
}

} // namespace lisan_al_gaib::protocol
