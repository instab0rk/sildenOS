/* The MCU message layouts from Linux mt76 (BSD-3-Clause-Clear, MediaTek), compiled here to check the byte
   offsets that src/kernel/wifi.c writes by hand. */
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t __le16; typedef uint32_t __le32, u32; typedef uint16_t u16; typedef int8_t s8;
#define P __attribute__((packed))
struct mcu_txd { __le32 txd[8]; __le16 len, pq_id; u8 cid, pkt_type, set_query, seq, uc_d2b0_rev, ext_cid, s2d_index, ext_cid_ack; u32 rsv[5]; } P;
struct uni_txd { __le32 txd[8]; __le16 len, cid; u8 rsv, pkt_type, frag_n, seq; __le16 checksum; u8 s2d_index, option; u8 rsv1[4]; } P;
struct rxd { __le32 rxd[6]; __le16 len, pkt_type_id; u8 eid, seq, option, rsv, ext_eid, rsv1[2], s2d_index; } P;
struct bss_basic { __le16 tag, len; u8 active, omac_idx, hw_bss_idx, band_idx; __le32 conn_type; u8 conn_state, wmm_idx, bssid[6]; __le16 bmc_tx_wlan_idx, bcn_interval; u8 dtim_period, phymode; __le16 sta_idx, nonht_basic_phy; u8 phymode_ext, link_idx; } P;
struct rlm { __le16 tag, len; u8 control_channel, center_chan, center_chan2, bw, tx_streams, rx_streams, short_st, ht_op_info, sco, band, pad[2]; } P;
struct dev_req { struct { u8 omac_idx, band_idx; __le16 pad; } P hdr; struct { __le16 tag, len; u8 active, link_idx, omac_addr[6]; } P tlv; } P;
struct sta_req_hdr { u8 bss_idx, wlan_idx_lo; __le16 tlv_num; u8 is_tlv_append, muar_idx, wlan_idx_hi, rsv; } P;
struct sta_rec_basic { __le16 tag, len; __le32 conn_type; u8 conn_state, qos; __le16 aid; u8 peer_addr[6]; __le16 extra_info; } P;
struct sta_rec_phy { __le16 tag, len; __le16 basic_rate; u8 phy_type, ampdu, rts_policy, rcpi, max_ampdu_len, rsv[1]; } P;
struct sta_rec_ra { __le16 tag, len; __le16 legacy; u8 rx_mcs_bitmask[10]; } P;
struct sta_rec_state { __le16 tag, len; __le32 flags; u8 state, vht_opmode, action, rsv[1]; } P;
struct wtbl_req_hdr { u8 wlan_idx_lo, operation; __le16 tlv_num; u8 wlan_idx_hi, rsv[3]; } P;
struct wtbl_generic { __le16 tag, len; u8 peer_addr[6], muar_idx, skip_tx, cf_ack, qos, mesh, adm; __le16 partial_aid; u8 baf_en, aad_om; } P;
struct wtbl_rx { __le16 tag, len; u8 rcid, rca1, rca2, rv, rsv[4]; } P;
struct wtbl_hdr_trans { __le16 tag, len; u8 to_ds, from_ds, no_rx_trans, rsv; } P;
struct sec_key { u8 cipher_id, cipher_len, key_id, key_len, key[32]; } P;
struct sta_rec_sec { __le16 tag, len; u8 add, n_cipher, rsv[2]; struct sec_key key[2]; } P;
struct scan_ssid { __le32 ssid_len; u8 ssid[32]; } P;
struct scan_chan { u8 band, channel_num; } P;
struct hw_scan_req { u8 seq_num, bss_idx, scan_type, ssid_type, ssids_num, probe_req_num, scan_func, version; struct scan_ssid ssids[4]; __le16 probe_delay_time, channel_dwell_time, timeout_value; u8 channel_type, channels_num; struct scan_chan channels[32]; __le16 ies_len; u8 ies[600]; u8 ext_channels_num, ext_ssids_num; __le16 channel_min_dwell_time; struct scan_chan ext_channels[32]; struct scan_ssid ext_ssids[6]; u8 bssid[6], random_mac[6], pad[63], ssid_type_ext; } P;
struct roc_req { struct { u8 rsv[4]; } P hdr; struct { __le16 tag, len; u8 bss_idx, tokenid, control_channel, sco, band, bw, center_chan, center_chan2, bw_from_ap, center_chan_from_ap, center_chan2_from_ap, reqtype; __le32 maxinterval; u8 dbdcband, rsv[3]; } P roc; } P;
struct roc_abort { struct { u8 rsv[4]; } P hdr; struct { __le16 tag, len; u8 bss_idx, tokenid, dbdcband, rsv[5]; } P abort; } P;
struct roc_grant { __le16 tag, len; u8 bss_idx, tokenid, status, primarychannel, rfsco, rfband, channelwidth, centerfreqseg1, centerfreqseg2, reqtype, dbdcband, rsv[1]; __le32 max_interval; } P;
struct chan_info { u8 control_ch, center_ch, bw, tx_streams_num, rx_streams, switch_reason, band_idx, center_ch2; __le16 cac_case; u8 channel_band, rsv0; __le32 outband_freq; u8 txpower_drop, ap_bw, ap_center_ch, rsv1[57]; } P;
struct rxfilter { u8 rsv[4]; u8 mode, rsv2[3]; __le32 fif, bit_map; u8 bit_op, pad[51]; } P;
struct edca { __le16 cw_min, cw_max, txop, aifs; u8 guardtime, acm; } P;
struct set_tx { struct edca edca[4]; u8 bss_idx, qos, wmm_idx, pad; } P;
struct txpwr_tlv { u8 ver, pad0; __le16 len; u8 n_chan, band, last_msg, pad1; u8 alpha2[4]; u8 pad2[32]; } P;
struct sku { u8 channel; s8 pwr_limit[161]; } P;
struct chan_domain { u8 alpha2[4]; u8 bw_2g, bw_5g, bw_6g, pad, n_2ch, n_5ch, n_6ch, pad2; } P;
struct patch_hdr { char build_date[16], platform[4]; u32 hw_sw_ver, patch_ver; u16 checksum, rsv; struct { u32 patch_ver, subsys, feature, n_region, crc; u32 rsv[11]; } desc; } P;
struct patch_sec { u32 type, offs, size; union { u32 spec[13]; struct { u32 addr, len, sec_key_idx, align_len; u32 rsv[9]; } info; }; } P;
struct fw_trailer { u8 chip_id, eco_code, n_region, format_ver, format_flag, rsv[2]; char fw_ver[10], build_date[15]; __le32 crc; } P;
struct fw_region { __le32 decomp_crc, decomp_len, decomp_blk_sz; u8 rsv[4]; __le32 addr, len; u8 feature_set, type, rsv1[14]; } P;
struct wtbl_ht { __le16 tag, len; u8 ht, ldpc, af, mm, rsv[4]; } P;
struct wtbl_smps { __le16 tag, len; u8 smps, rsv[3]; } P;
struct sta_rec_ht { __le16 tag, len; __le16 ht_cap; u16 rsv; } P;
struct bcnft_req { struct { u8 bss_idx, pad[3]; } P hdr; struct { __le16 tag, len; __le16 bcn_interval; u8 dtim_period, pad; } P bcnft; } P;
struct ps_req { struct { u8 bss_idx, pad[3]; } P hdr; struct { __le16 tag, len; u8 ps_state, pad[3]; } P ps; } P;
struct bl_event { u8 bss_idx, reason, pad[2]; } P;
struct dbg_msg { __le16 id; u8 type, flag; __le32 value; __le16 len; u8 content[512]; } P;
struct hw_txp { __le16 msdu_id[4]; struct { __le32 buf0; __le16 len0, len1; __le32 buf1; } P ptr[2]; } P;
static int bad;
#define CHECK(expr, want) do { long g = (long)(expr); if (g != (want)) { printf("FAIL %-60s is %ld, wifi.c uses %d\n", #expr, g, want); bad++; } else n++; } while (0)
int main(void) {
    int n = 0;
    CHECK(sizeof(struct mcu_txd), 64); CHECK(offsetof(struct mcu_txd, cid), 36); CHECK(offsetof(struct mcu_txd, ext_cid), 41); CHECK(offsetof(struct mcu_txd, ext_cid_ack), 43);
    CHECK(sizeof(struct uni_txd), 48); CHECK(offsetof(struct uni_txd, cid), 34); CHECK(offsetof(struct uni_txd, seq), 39); CHECK(offsetof(struct uni_txd, option), 43);
    CHECK(sizeof(struct rxd), 36); CHECK(offsetof(struct rxd, eid), 28); CHECK(offsetof(struct rxd, seq), 29); CHECK(offsetof(struct rxd, option), 30); CHECK(offsetof(struct rxd, ext_eid), 32);
    CHECK(sizeof(struct bss_basic), 32); CHECK(offsetof(struct bss_basic, conn_type), 8); CHECK(offsetof(struct bss_basic, conn_state), 12); CHECK(offsetof(struct bss_basic, bssid), 14);
    CHECK(offsetof(struct bss_basic, bmc_tx_wlan_idx), 20); CHECK(offsetof(struct bss_basic, bcn_interval), 22); CHECK(offsetof(struct bss_basic, dtim_period), 24); CHECK(offsetof(struct bss_basic, phymode), 25);
    CHECK(offsetof(struct bss_basic, sta_idx), 26); CHECK(offsetof(struct bss_basic, nonht_basic_phy), 28);
    CHECK(sizeof(struct rlm), 16); CHECK(offsetof(struct rlm, band), 13);
    CHECK(sizeof(struct dev_req), 16); CHECK(offsetof(struct dev_req, tlv.omac_addr), 10);
    CHECK(sizeof(struct sta_req_hdr), 8); CHECK(sizeof(struct sta_rec_basic), 20); CHECK(offsetof(struct sta_rec_basic, aid), 10); CHECK(offsetof(struct sta_rec_basic, peer_addr), 12); CHECK(offsetof(struct sta_rec_basic, extra_info), 18);
    CHECK(sizeof(struct sta_rec_phy), 12); CHECK(offsetof(struct sta_rec_phy, phy_type), 6); CHECK(offsetof(struct sta_rec_phy, rcpi), 9);
    CHECK(sizeof(struct sta_rec_ra), 16); CHECK(sizeof(struct sta_rec_state), 12); CHECK(offsetof(struct sta_rec_state, state), 8);
    CHECK(sizeof(struct wtbl_req_hdr), 8); CHECK(sizeof(struct wtbl_generic), 20); CHECK(offsetof(struct wtbl_generic, muar_idx), 10); CHECK(offsetof(struct wtbl_generic, partial_aid), 16);
    CHECK(sizeof(struct wtbl_rx), 12); CHECK(offsetof(struct wtbl_rx, rca1), 5); CHECK(sizeof(struct wtbl_hdr_trans), 8); CHECK(offsetof(struct wtbl_hdr_trans, no_rx_trans), 6);
    CHECK(sizeof(struct sec_key), 36); CHECK(sizeof(struct sta_rec_sec), 80); CHECK(sizeof(struct sta_rec_sec) - sizeof(struct sec_key), 44); CHECK(offsetof(struct sta_rec_sec, key), 8);
    CHECK(sizeof(struct hw_scan_req), 1186); CHECK(offsetof(struct hw_scan_req, channel_type), 158); CHECK(offsetof(struct hw_scan_req, channels_num), 159); CHECK(offsetof(struct hw_scan_req, channels), 160);
    CHECK(offsetof(struct hw_scan_req, ies_len), 224); CHECK(offsetof(struct hw_scan_req, ies), 226); CHECK(offsetof(struct hw_scan_req, bssid), 1110);
    CHECK(sizeof(struct roc_req), 28); CHECK(offsetof(struct roc_req, roc.control_channel), 10); CHECK(offsetof(struct roc_req, roc.band), 12); CHECK(offsetof(struct roc_req, roc.center_chan), 14);
    CHECK(offsetof(struct roc_req, roc.center_chan_from_ap), 17); CHECK(offsetof(struct roc_req, roc.reqtype), 19); CHECK(offsetof(struct roc_req, roc.maxinterval), 20); CHECK(offsetof(struct roc_req, roc.dbdcband), 24);
    CHECK(sizeof(struct roc_req) - 4, 24); CHECK(sizeof(struct roc_abort), 16); CHECK(offsetof(struct roc_abort, abort.dbdcband), 10);
    CHECK(36 + 4 + offsetof(struct roc_grant, status), 46);
    CHECK(sizeof(struct chan_info), 76); CHECK(offsetof(struct chan_info, channel_band), 10);
    CHECK(sizeof(struct rxfilter), 68); CHECK(offsetof(struct rxfilter, fif), 8);
    CHECK(sizeof(struct edca), 10); CHECK(sizeof(struct set_tx), 44); CHECK(offsetof(struct set_tx, bss_idx), 40);
    CHECK(sizeof(struct txpwr_tlv), 44); CHECK(offsetof(struct txpwr_tlv, alpha2), 8); CHECK(sizeof(struct sku), 162);
    CHECK(sizeof(struct chan_domain), 12); CHECK(offsetof(struct chan_domain, n_2ch), 8);
    CHECK(sizeof(struct patch_hdr), 96); CHECK(offsetof(struct patch_hdr, desc.n_region), 44); CHECK(sizeof(struct patch_sec), 64); CHECK(offsetof(struct patch_sec, info.addr), 12); CHECK(offsetof(struct patch_sec, info.sec_key_idx), 20);
    CHECK(sizeof(struct fw_trailer), 36); CHECK(offsetof(struct fw_trailer, fw_ver), 7); CHECK(offsetof(struct fw_trailer, build_date), 17);
    CHECK(sizeof(struct fw_region), 40); CHECK(offsetof(struct fw_region, addr), 16); CHECK(offsetof(struct fw_region, len), 20); CHECK(offsetof(struct fw_region, feature_set), 24);
    CHECK(36 + offsetof(struct dbg_msg, type), 38); CHECK(36 + offsetof(struct dbg_msg, len), 44); CHECK(36 + offsetof(struct dbg_msg, content), 46);
    CHECK(sizeof(struct hw_txp), 32); CHECK(32 + offsetof(struct hw_txp, ptr[0].buf0), 40); CHECK(32 + offsetof(struct hw_txp, ptr[0].len0), 44);
    CHECK(sizeof(struct wtbl_ht), 12); CHECK(offsetof(struct wtbl_ht, af), 6); CHECK(offsetof(struct wtbl_ht, mm), 7); CHECK(sizeof(struct wtbl_smps), 8); CHECK(sizeof(struct sta_rec_ht), 8);
    CHECK(offsetof(struct sta_rec_phy, ampdu), 7); CHECK(offsetof(struct sta_rec_ra, rx_mcs_bitmask), 6); CHECK(offsetof(struct sta_rec_basic, qos), 9); CHECK(offsetof(struct wtbl_generic, qos), 13);
    CHECK(offsetof(struct hw_scan_req, ext_channels_num), 826); CHECK(offsetof(struct hw_scan_req, ssid_type), 3); CHECK(offsetof(struct hw_scan_req, ssids_num), 4); CHECK(offsetof(struct hw_scan_req, ssids), 8); CHECK(offsetof(struct hw_scan_req, ssids[0].ssid), 12); CHECK(offsetof(struct hw_scan_req, ssid_type_ext), 1185); CHECK(offsetof(struct hw_scan_req, ext_channels), 830);
    CHECK(sizeof(struct bcnft_req), 12); CHECK(offsetof(struct bcnft_req, bcnft.bcn_interval), 8); CHECK(offsetof(struct bcnft_req, bcnft.dtim_period), 10);
    CHECK(sizeof(struct ps_req), 12); CHECK(offsetof(struct ps_req, ps.ps_state), 8); CHECK(offsetof(struct rxfilter, bit_map), 12); CHECK(offsetof(struct rxfilter, bit_op), 16);
    CHECK(36 + offsetof(struct bl_event, reason), 37);
    printf("%d layout checks, %s\n", n + bad, bad ? "FAILED" : "ALL PASSED"); return bad != 0;
}
