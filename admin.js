/* A 部分界面：项目与人员、设备台账。复用 index.html 的壳、弹窗、提示与当前数据对象。 */
const Admin = (() => {
  const PAGE_SIZE = 10;
  const ORG_TABS = ["项目台账", "人员名册"];
  const ORG_TITLES = ["项目与人员", "设备台账"];
  const ORG_VIEW = 5;
  const DEVICE_VIEW = 6;
  const state = {
    orgTab: 0,
    orgKw: "",
    orgProject: "",
    devKw: "",
    devProject: "",
    devStatus: "",
    devBorrower: "",
    devPage: 1,
  };

  function validDate(s) {
    const m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(s || "");
    if (!m) return false;
    const d = new Date(Date.UTC(+m[1], +m[2] - 1, +m[3]));
    return d.getUTCFullYear() === +m[1] && d.getUTCMonth() === +m[2] - 1 && d.getUTCDate() === +m[3];
  }

  function metric(name, value, color, iconKey) {
    return `<div class="card" style="--ink:${color};--bg:${color}13"><div class="flex"><i>${icon(iconKey, 20)}</i>${name}</div><strong>${value}</strong></div>`;
  }

  function metricCards(items) {
    return `<div class="cards">${items.map((x) => metric(...x)).join("")}</div>`;
  }

  function shellHeader(title) {
    return `<div class="flex crumb"><span class="muted">实验设备管理系统</span>${icon("right", 14)}${title}</div><div class="tools"><span class="flex muted">${icon("date", 16)}${today}　星期${"日一二三四五六"[new Date().getDay()]}</span><span class="mode flex" onclick="if(!native&&innerWidth<=900)resetDemo()"><i class="dot"></i>${native ? "C++ 已连接" : "演示模式"}</span></div>`;
  }

  function dirtyNotice() {
    return dirty
      ? '<div class="notice">当前更改尚未保存，请检查存储权限。<button onclick="retry()">重试保存</button></div>'
      : "";
  }

  return {
    reset() {
      state.orgTab = 0;
      state.orgKw = "";
      state.orgProject = "";
      state.devKw = "";
      state.devProject = "";
      state.devStatus = "";
      state.devBorrower = "";
      state.devPage = 1;
    },

    // 演示模式：把 B 的浏览器演示数据补全为与原生模式一致的字段结构。
    seed(data) {
      const descriptions = [
        "多源感知与边缘智能研究",
        "机器人运动控制与人机协作",
        "嵌入式软硬件与实时系统",
        "视觉检测与图像理解",
        "室内外定位与自主导航",
      ];
      data.people.forEach((u, i) => {
        u.id = "U" + pad(i + 1);
        u.role = i % 5 === 0 ? "项目负责人" : i % 5 === 1 ? "青年研究员" : "研究生";
        u.phone = "1380000" + String(i + 1).padStart(4, "0");
      });
      data.records.forEach((r) => {
        const n = String(r.u || "").replace(/^U/, "");
        r.u = "U" + pad(Number(n));
      });
      data.projects.forEach((p, i) => {
        p.leader = "U" + pad(i + 1);
        p.desc = descriptions[i] || "";
      });
      data.devices.forEach((d, i) => {
        d.purchase = "2023-" + pad(1 + (i % 12)) + "-" + pad(3 + (i % 20));
      });
      // 与原生演示数据保持一致：EQ-029 报废、EQ-030 维修。
      const lost = data.devices.find((d) => d.id === "EQ-029");
      const repair = data.devices.find((d) => d.id === "EQ-030");
      if (lost && lost.state === 0) {
        const r = [...data.records].reverse().find((x) => x.d === lost.id && x.back);
        if (r) {
          r.cond = 3;
          r.note = "归还途中遗失";
          lost.state = 3;
        }
      }
      if (repair && repair.state === 0) {
        const r = [...data.records].reverse().find((x) => x.d === repair.id && x.back);
        if (r) {
          r.cond = 2;
          r.note = "外壳破损，送修";
          repair.state = 2;
        }
      }
      return data;
    },

    nav(view) {
      return `<div class="group">基础信息</div><a href="#admin-org" class="${view === ORG_VIEW ? "active" : ""}" onclick="go(${ORG_VIEW});return false">${icon("team")}项目与人员</a><a href="#admin-devices" class="${view === DEVICE_VIEW ? "active" : ""}" onclick="go(${DEVICE_VIEW});return false">${icon("ledger")}设备台账</a>`;
    },

    filter(key, value) {
      state[key] = value;
      if (key === "devKw" || key === "devProject" || key === "devStatus" || key === "devBorrower") {
        state.devPage = 1;
        this.deviceRows();
      } else {
        this.orgRows();
      }
    },

    orgTabTo(tab) {
      state.orgTab = tab;
      state.orgKw = "";
      state.orgProject = "";
      render();
    },

    viewProjectPeople(id) {
      state.orgTab = 1;
      state.orgKw = "";
      state.orgProject = id;
      render();
    },

    pageTo(n) {
      state.devPage = n;
      this.deviceRows();
    },

    activeRecord(deviceId) {
      return db.records.find((r) => r.d === deviceId && !r.back);
    },

    render(view) {
      today = day();
      const late = db.records.filter((r) => status(r) === 2).length;
      $("nav").innerHTML =
        this.nav(view) +
        titles
          .map(
            (name, i) =>
              `${i === 0 ? '<div class="group">设备流转</div>' : i === 3 ? '<div style="margin-top:30px" class="group">数据管理</div>' : ""}<a href="#${icons[i]}" class="${view === i ? "active" : ""}" onclick="go(${i});return false">${icon(icons[i])}${name}${i === 2 && late ? '<span class="count">' + late + "</span>" : ""}</a>`,
          )
          .join("");
      $("footer").innerHTML = native
        ? '<button onclick="location.reload()">' + icon("reset") + "刷新数据</button>"
        : '<button onclick="resetDemo()">' + icon("reset", 15) + "重置演示数据</button>";
      $("header").innerHTML = shellHeader(ORG_TITLES[view - ORG_VIEW]);
      if (view === ORG_VIEW) this.renderOrg();
      else this.renderDevices();
    },

    renderOrg() {
      const tab = state.orgTab;
      const actions = `<button onclick="Admin.openProject()">${icon("plus", 16)}登记项目</button><button class="primary" onclick="Admin.openPerson()">${icon("plus")}登记人员</button>`;
      const projectSelect =
        tab === 1
          ? `<select aria-label="按项目筛选人员" onchange="Admin.filter('orgProject', this.value)"><option value="">全部项目</option>${options(db.projects, state.orgProject)}</select>`
          : "";
      const placeholder = tab === 0 ? "搜索项目、负责人或简介" : "搜索姓名、编号、角色或电话";
      $("article").innerHTML = `<div class="between title"><div><h1>项目与人员</h1><p>登记科研项目、维护负责人及项目成员，支持按关键字和项目筛选</p></div><div class="tools">${actions}</div></div>${dirtyNotice()}${metricCards([
        ["项目总数", db.projects.length, "#326df6", "folder"],
        ["在册人员", db.people.length, "#0aa588", "team"],
        ["设备总数", db.devices.length, "#de870c", "box"],
        ["当前可借", db.devices.filter((d) => d.state === 0).length, "#7c5cfc", "check"],
      ])}<section class="panel">
        <div class="between bar"><h2>${ORG_TABS[tab]}</h2><div class="tools"><div class="search">${icon("search", 16)}<input type="search" placeholder="${placeholder}" value="${esc(state.orgKw)}" oninput="Admin.filter('orgKw', this.value)" /></div>${projectSelect}</div></div>
        <div class="tabs">${ORG_TABS.map((s, i) => `<button class="${i === tab ? "on" : ""}" onclick="Admin.orgTabTo(${i})">${s}</button>`).join("")}</div>
        <div id="adminRows"></div>
      </section>`;
      this.orgRows();
    },

    orgRows() {
      const host = $("#adminRows");
      if (!host) return;
      const q = state.orgKw.trim().toLowerCase();
      if (state.orgTab === 0) {
        const rows = db.projects
          .slice()
          .sort((a, b) => a.id.localeCompare(b.id))
          .filter((p) => {
            const leaderName = p.leader ? person(p.leader) : "";
            return (
              !q ||
              [p.id, p.name, p.leader || "", leaderName, p.desc || ""].join(" ").toLowerCase().includes(q)
            );
          });
        const table = `<div class="scroll"><table><thead><tr>${["项目编号", "项目名称", "负责人", "项目简介", "自有设备", "项目人员", "操作"].map((h) => `<th>${h}</th>`).join("")}</tr></thead><tbody>${rows
          .map((p) => {
            const leader = p.leader
              ? `${esc(person(p.leader))}<small class="admin-sub">${esc(p.leader)}</small>`
              : '<span class="muted">未指定</span>';
            const devices = db.devices.filter((d) => d.p === p.id).length;
            const members = db.people.filter((u) => u.p === p.id).length;
            return `<tr><td><div class="cell"><div><b>${esc(p.id)}</b></div></div></td><td><b>${esc(p.name)}</b></td><td>${leader}</td><td class="admin-wrap">${p.desc ? esc(p.desc) : '<span class="muted">—</span>'}</td><td>${devices}</td><td>${members}</td><td><div class="flex admin-actions"><button class="link" data-id="${esc(p.id)}" onclick="Admin.viewProjectPeople(this.dataset.id)">查看成员</button><button class="link" data-id="${esc(p.id)}" onclick="Admin.openProject(this.dataset.id)">编辑</button></div></td></tr>`;
          })
          .join("")}</tbody></table></div>`;
        host.innerHTML =
          (rows.length ? table : '<div class="empty">没有符合条件的项目</div>') +
          `<div class="between bar"><small>共 ${rows.length} 个项目</small><span></span></div>`;
        return;
      }

      const rows = db.people
        .slice()
        .sort((a, b) => a.id.localeCompare(b.id))
        .filter((u) => {
          if (state.orgProject && u.p !== state.orgProject) return false;
          return (
            !q ||
            [u.id, u.name, pn(u.p), u.role || "", u.phone || ""].join(" ").toLowerCase().includes(q)
          );
        });
      const table = `<div class="scroll"><table><thead><tr>${["人员", "所属项目", "角色 / 职称", "联系电话", "操作"].map((h) => `<th>${h}</th>`).join("")}</tr></thead><tbody>${rows
        .map(
          (u) => `<tr><td><div class="cell"><span class="avatar">${esc((u.name || "?").slice(0, 1))}</span><div><b>${esc(u.name)}</b><small>${esc(u.id)}</small></div></div></td><td><span class="admin-role">${esc(pn(u.p))}</span></td><td>${esc(u.role || "—")}</td><td>${esc(u.phone || "—")}</td><td><button class="link" data-id="${esc(u.id)}" onclick="Admin.openPerson(this.dataset.id)">编辑</button></td></tr>`,
        )
        .join("")}</tbody></table></div>`;
      host.innerHTML =
        (rows.length ? table : '<div class="empty">没有符合条件的人员</div>') +
        `<div class="between bar"><small>共 ${rows.length} 名人员</small><span></span></div>`;
    },

    renderDevices() {
      const counts = [0, 0, 0, 0];
      db.devices.forEach((d) => {
        if (counts[d.state] !== undefined) counts[d.state]++;
      });
      const overdue = db.records.filter((r) => status(r) === 2).length;
      const statusOptions = states
        .map(
          (name, i) =>
            `<option value="${i}" ${state.devStatus === String(i) ? "selected" : ""}>${name}</option>`,
        )
        .join("");
      $("article").innerHTML = `<div class="between title"><div><h1>设备台账</h1><p>登记与维护设备信息，按项目、状态、名称及借用人查询设备归属与借用情况。${overdue ? `当前有 ${overdue} 台设备逾期未还。` : "当前没有逾期未还设备。"}</p></div><div class="tools"><button onclick="go(4)">${icon("export", 16)}导出数据</button><button class="primary" onclick="Admin.openDevice()">${icon("plus")}登记设备</button></div></div>${dirtyNotice()}${metricCards([
        ["设备总数", db.devices.length, "#326df6", "box"],
        ["可借用", counts[0], "#0aa588", "check"],
        ["当前借出", counts[1], "#de870c", "clock"],
        ["维修 / 报废", counts[2] + counts[3], "#e15c51", "bell"],
      ])}<section class="panel">
        <div class="between bar"><h2>设备查询</h2><div class="tools admin-filters">
          <div class="search">${icon("search", 16)}<input type="search" placeholder="搜索设备名称、编号或型号" value="${esc(state.devKw)}" oninput="Admin.filter('devKw', this.value)" /></div>
          <select aria-label="按项目筛选" onchange="Admin.filter('devProject', this.value)"><option value="">全部项目</option>${options(db.projects, state.devProject)}</select>
          <select aria-label="按设备状态筛选" onchange="Admin.filter('devStatus', this.value)"><option value="">全部状态</option>${statusOptions}</select>
          <div class="search admin-narrow">${icon("search", 16)}<input type="search" placeholder="借用人姓名 / 编号" value="${esc(state.devBorrower)}" oninput="Admin.filter('devBorrower', this.value)" /></div>
        </div></div>
        <p class="admin-hint admin-filter-note">按项目筛选时，显示该项目自有以及当前借入的设备；状态按设备当前状态判断，借用人条件针对当前未归还记录。</p>
        <div id="adminRows"></div>
      </section>`;
      this.deviceRows();
    },

    deviceRows() {
      const host = $("#adminRows");
      if (!host) return;
      const q = state.devKw.trim().toLowerCase();
      const borrowerQ = state.devBorrower.trim().toLowerCase();
      const projectId = state.devProject;
      const rows = db.devices
        .slice()
        .sort((a, b) => a.id.localeCompare(b.id))
        .filter((d) => {
          const r = this.activeRecord(d.id);
          if (projectId && d.p !== projectId && !(r && r.p === projectId)) return false;
          if (q && ![d.id, d.name, d.model || ""].join(" ").toLowerCase().includes(q)) return false;
          if (state.devStatus !== "" && String(d.state) !== state.devStatus) return false;
          if (borrowerQ) {
            if (!r) return false;
            if (![r.u, person(r.u)].join(" ").toLowerCase().includes(borrowerQ)) return false;
          }
          return true;
        });
      const total = rows.length;
      const pages = Math.max(1, Math.ceil(total / PAGE_SIZE));
      state.devPage = Math.min(Math.max(1, state.devPage), pages);
      const shown = rows.slice((state.devPage - 1) * PAGE_SIZE, state.devPage * PAGE_SIZE);
      const body = shown
        .map((d) => {
          const r = this.activeRecord(d.id);
          const st = Number(d.state);
          const stateClass = ["done", "", "due", "late"][st] || "";
          const stateLabel = states[st] || "未知";
          const borrower = r
            ? `<div class="cell"><div><b>${esc(pn(r.p))}</b><small>${esc(person(r.u))} · ${esc(r.u)}</small></div></div>`
            : '<span class="muted">—</span>';
          const borrowInfo = r
            ? `${badge(r)}<div class="admin-sub">应还 ${esc(r.due)}</div>`
            : '<span class="muted">无在借记录</span>';
          return `<tr><td>${thumb(d)}</td><td>${esc(d.model || "—")}</td><td>${esc(pn(d.p))}</td><td>${esc(d.place || "—")}</td><td><span class="tag ${stateClass}"><i class="dot"></i>${stateLabel}</span></td><td>${borrower}</td><td>${borrowInfo}</td><td><button class="link" data-id="${esc(d.id)}" onclick="Admin.openDevice(this.dataset.id)">编辑</button></td></tr>`;
        })
        .join("");
      const pager = total
        ? `<div class="flex"><button aria-label="上一页" ${state.devPage === 1 ? "disabled" : ""} onclick="Admin.pageTo(${state.devPage - 1})">${icon("left", 14)}</button>${Array.from(
            { length: pages },
            (_, i) => i + 1,
          )
            .filter((n) => Math.abs(n - state.devPage) < 3)
            .map(
              (n) =>
                `<button class="${state.devPage === n ? "primary" : ""}" onclick="Admin.pageTo(${n})">${n}</button>`,
            )
            .join("")}<button aria-label="下一页" ${state.devPage >= pages ? "disabled" : ""} onclick="Admin.pageTo(${state.devPage + 1})">${icon("right", 14)}</button></div>`
        : "";
      host.innerHTML = `<div class="scroll"><table><thead><tr>${["设备信息", "型号", "归属项目", "存放位置", "状态", "当前使用方", "借用情况", "操作"].map((h) => `<th>${h}</th>`).join("")}</tr></thead><tbody>${body}</tbody></table></div>${total ? "" : '<div class="empty">没有符合条件的设备</div>'}<div class="between bar pager"><small>共 ${total} 台设备${total ? `，第 ${state.devPage} / ${pages} 页` : ""}</small>${pager}</div>`;
    },

    async persist(op, payload, applyLocal) {
      if (native) {
        await api(op, payload);
        return;
      }
      if (localStorage.getItem(key) !== snapshot) throw Error("数据已在其他窗口更新，请刷新页面");
      applyLocal();
      retrySave();
    },

    openProject(id) {
      const editing = typeof id === "string" && id.length > 0;
      const project = editing ? db.projects.find((x) => x.id === id) : null;
      if (editing && !project) return toast("项目不存在，请刷新后重试");
      const members = project ? db.people.filter((u) => u.p === project.id).sort((a, b) => a.id.localeCompare(b.id)) : [];
      const leaderOptions = `<option value="">暂不指定</option>${members
        .map(
          (u) =>
            `<option value="${esc(u.id)}" ${project && u.id === project.leader ? "selected" : ""}>${esc(u.name)} · ${esc(u.id)}</option>`,
        )
        .join("")}`;
      const body = `<div class="admin-form"><p class="admin-hint">${editing ? "修改项目基本信息；负责人只能从本项目成员中选择。" : "项目编号唯一。登记项目后，请在“人员名册”中登记成员，再编辑项目指定负责人。"}</p><div class="form-grid"><label>项目编号<input name="id" required autocomplete="off" placeholder="如 P06" value="${esc(project ? project.id : "")}" ${editing ? "disabled" : ""} /></label><label>项目名称<input name="name" required placeholder="如 智能感知" value="${esc(project ? project.name : "")}" /></label><label class="full">项目负责人<select name="leader" ${editing ? "" : "disabled"}>${editing ? leaderOptions : '<option value="">登记后指定</option>'}</select></label><label class="full">项目简介<textarea name="desc" placeholder="研究方向、项目目标等（可选）">${esc(project ? project.desc || "" : "")}</textarea></label></div></div>`;
      popup(editing ? "修改项目" : "登记项目", body, editing ? "保存修改" : "确认登记", async (v) => {
        const projectId = editing ? project.id : (v.id || "").trim();
        const name = (v.name || "").trim();
        const leader = editing ? v.leader || "" : "";
        const desc = (v.desc || "").trim();
        if (!projectId) throw Error("请填写项目编号");
        if (!name) throw Error("请填写项目名称");
        if (!editing && db.projects.some((x) => x.id === projectId)) throw Error("项目编号已存在");
        if (leader && !db.people.some((u) => u.id === leader && u.p === project.id))
          throw Error("负责人必须是本项目成员");
        if (editing) {
          await this.persist("project_update", { id: project.id, name, leader, desc }, () => {
            project.name = name;
            project.leader = leader;
            project.desc = desc;
          });
        } else {
          await this.persist("project_add", { id: projectId, name, leader, desc }, () => {
            db.projects.push({ id: projectId, name, leader, desc });
          });
        }
        modal.close();
        render();
        toast(dirty ? "更改尚未保存，请检查存储权限" : editing ? "项目已更新" : "项目已登记");
      });
    },

    openPerson(id) {
      const editing = typeof id === "string" && id.length > 0;
      const member = editing ? db.people.find((x) => x.id === id) : null;
      if (editing && !member) return toast("人员不存在，请刷新后重试");
      if (!db.projects.length) return toast("请先登记项目，再登记人员");
      const leaderOf = editing ? db.projects.find((p) => p.leader === member.id) : null;
      const locked = !!leaderOf;
      const currentProject = editing ? member.p : state.orgProject || db.projects[0].id;
      const body = `<div class="admin-form"><p class="admin-hint">${editing ? "修改人员信息；所属项目决定借用登记时可选的借用人。" : "人员编号唯一，登记后即可在借用登记中选择。"}</p><div class="form-grid"><label>人员编号<input name="id" required autocomplete="off" placeholder="如 U16" value="${esc(member ? member.id : "")}" ${editing ? "disabled" : ""} /></label><label>姓名<input name="name" required placeholder="真实姓名" value="${esc(member ? member.name : "")}" /></label><label class="full">所属项目<select name="p" required ${locked ? "disabled" : ""}>${options(db.projects, currentProject)}</select></label><label>角色 / 职称<input name="role" placeholder="如 研究生" value="${esc(member ? member.role || "" : "")}" /></label><label>联系电话<input name="phone" type="tel" placeholder="可选" value="${esc(member ? member.phone || "" : "")}" /></label></div>${locked ? `<p class="admin-hint">该人员是“${esc(leaderOf.name)}”的项目负责人；如需调整所属项目，请先在项目台账中更换负责人。</p>` : ""}</div>`;
      popup(editing ? "修改人员" : "登记人员", body, editing ? "保存修改" : "确认登记", async (v) => {
        const personId = editing ? member.id : (v.id || "").trim();
        const name = (v.name || "").trim();
        const projectId = locked ? member.p : (v.p || "").trim();
        const role = (v.role || "").trim();
        const phone = (v.phone || "").trim();
        if (!personId) throw Error("请填写人员编号");
        if (!name) throw Error("请填写姓名");
        if (!projectId) throw Error("请选择所属项目");
        if (!editing && db.people.some((x) => x.id === personId)) throw Error("人员编号已存在");
        if (editing) {
          await this.persist("person_update", { id: member.id, name, p: projectId, role, phone }, () => {
            member.name = name;
            member.p = projectId;
            member.role = role;
            member.phone = phone;
          });
        } else {
          await this.persist("person_add", { id: personId, name, p: projectId, role, phone }, () => {
            db.people.push({ id: personId, name, p: projectId, role, phone });
          });
        }
        modal.close();
        render();
        toast(dirty ? "更改尚未保存，请检查存储权限" : editing ? "人员信息已更新" : "人员已登记");
      });
    },

    openDevice(id) {
      const editing = typeof id === "string" && id.length > 0;
      const device = editing ? db.devices.find((x) => x.id === id) : null;
      if (editing && !device) return toast("设备不存在，请刷新后重试");
      if (!db.projects.length) return toast("请先登记项目，再登记设备");
      const active = editing ? this.activeRecord(device.id) : null;
      const locked = !!active;
      const currentProject = editing ? device.p : db.projects[0].id;
      const body = `<div class="admin-form"><p class="admin-hint">${editing ? "修改设备基础信息；设备状态由借还或归还登记自动维护。" : "新登记设备默认为“可借用”，设备编号唯一。"}</p><div class="form-grid"><label>设备编号<input name="id" required autocomplete="off" placeholder="如 EQ-031" value="${esc(device ? device.id : "")}" ${editing ? "disabled" : ""} /></label><label>设备名称<input name="name" required placeholder="如 数字示波器" value="${esc(device ? device.name : "")}" /></label><label>型号<input name="model" placeholder="厂商型号" value="${esc(device ? device.model || "" : "")}" /></label><label>归属项目<select name="p" required ${locked ? "disabled" : ""}><option value="">请选择项目</option>${options(db.projects, currentProject)}</select></label><label>购置日期<input name="purchase" type="date" value="${esc(device ? device.purchase || "" : "")}" /></label><label>存放位置<input name="place" placeholder="如 实验室 301" value="${esc(device ? device.place || "" : "")}" /></label></div>${locked ? `<p class="admin-hint">该设备当前借出中（借入项目：${esc(pn(active.p))}），归还前不能变更归属项目。</p>` : ""}</div>`;
      popup(editing ? "修改设备" : "登记设备", body, editing ? "保存修改" : "确认登记", async (v) => {
        const deviceId = editing ? device.id : (v.id || "").trim();
        const name = (v.name || "").trim();
        const model = (v.model || "").trim();
        const owner = locked ? device.p : (v.p || "").trim();
        const purchase = (v.purchase || "").trim();
        const place = (v.place || "").trim();
        if (!deviceId) throw Error("请填写设备编号");
        if (!name) throw Error("请填写设备名称");
        if (!owner) throw Error("请选择归属项目");
        if (purchase && !validDate(purchase)) throw Error("请填写有效的购置日期");
        if (!editing && db.devices.some((x) => x.id === deviceId))
          throw Error("设备编号已存在，请更换编号");
        if (editing) {
          await this.persist(
            "device_update",
            { id: device.id, name, model, p: owner, purchase, place },
            () => {
              device.name = name;
              device.model = model;
              device.p = owner;
              device.purchase = purchase;
              device.place = place;
            },
          );
        } else {
          await this.persist(
            "device_add",
            { id: deviceId, name, model, p: owner, purchase, place },
            () => {
              db.devices.push({
                id: deviceId,
                name,
                model,
                p: owner,
                state: 0,
                place,
                purchase,
              });
            },
          );
        }
        modal.close();
        render();
        toast(dirty ? "更改尚未保存，请检查存储权限" : editing ? "设备信息已更新" : "设备已登记");
      });
    },
  };
})();
window.Admin = Admin;
