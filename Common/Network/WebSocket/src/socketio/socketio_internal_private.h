// SPDX-FileCopyrightText: 2010-2023 Ascensio System SIA
// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

/*
 * Copyright (C) Ascensio System SIA, 2009-2026
 *
 * This program is a free software product. You can redistribute it and/or
 * modify it under the terms of the GNU Affero General Public License (AGPL)
 * version 3 as published by the Free Software Foundation, together with the
 * additional terms provided in the LICENSE file.
 *
 * This program is distributed WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. For
 * details, see the GNU AGPL at: https://www.gnu.org/licenses/agpl-3.0.html
 *
 * You can contact Ascensio System SIA by email at info@onlyoffice.com
 * or by postal mail at 20A-6 Ernesta Birznieka-Upisha Street, Riga,
 * LV-1050, Latvia, European Union.
 *
 * The interactive user interfaces in modified versions of the Program
 * are required to display Appropriate Legal Notices in accordance with
 * Section 5 of the GNU AGPL version 3.
 *
 * No trademark rights are granted under this License.
 *
 * All non-code elements of the Product, including illustrations,
 * icon sets, and technical writing content, are licensed under the
 * Creative Commons Attribution-ShareAlike 4.0 International License:
 * https://creativecommons.org/licenses/by-sa/4.0/legalcode
 *
 * This license applies only to such non-code elements and does not
 * modify or replace the licensing terms applicable to the Program's
 * source code, which remains licensed under the GNU Affero General
 * Public License v3.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#pragma once
#include "socketio_internal.h"
#include "url_utils.h"
#include <chrono>
#include <limits>
#include <memory>
#include <sioxx/sioxx.hpp>
#include "DesktopEditor/graphics/TemporaryCS.h"

namespace NSNetwork
{
    namespace NSWebSocket
    {
        class CIOWebSocket_private_tls : public CIOWebSocket_private
        {
        public:
            std::unique_ptr<sioxx::client> m_socket;
            std::shared_ptr<sioxx::socket> m_ns_socket;
            bool m_connecting_in_process{false};
            bool m_closing_in_progress{false};
            int  m_reconnect_attempts{std::numeric_limits<int>::max()};
            std::chrono::milliseconds m_reconnect_delay{2000};
            std::chrono::milliseconds m_reconnect_delay_max{30000};

        public:
            CIOWebSocket_private_tls(CIOWebSocket* base);
            ~CIOWebSocket_private_tls();

        public:
            virtual void open(const std::map<std::string, std::string>& query) override;
            virtual void send(const std::string& message_str) override;
            virtual void close() override;
            virtual void setReconnectInfo(const int& attemtCount, const int& delay, const int& delayMax) override;
        };
    }
}
